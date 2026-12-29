#include "xmms.h"
#include <X11/extensions/shape.h>

typedef struct
{
	GtkWidget *w;
	gint offset_x, offset_y;
	gint width, height;
} DockedWindow;

static Display *dock_display(void)
{
	return GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
}

static Window dock_window_xid(GtkWidget *w)
{
	GdkSurface *surface;

	if (!GTK_IS_NATIVE(w))
		return None;
	surface = gtk_native_get_surface(GTK_NATIVE(w));
	if (!surface || !GDK_IS_X11_SURFACE(surface))
		return None;
	return GDK_SURFACE_XID(surface);
}

void dock_get_widget_size(GtkWidget *w, gint *width, gint *height)
{
	Window xwin = dock_window_xid(w);
	XWindowAttributes attrs;

	if (xwin != None && XGetWindowAttributes(dock_display(), xwin, &attrs))
	{
		*width = attrs.width;
		*height = attrs.height;
		return;
	}
	*width = gtk_widget_get_size(w, GTK_ORIENTATION_HORIZONTAL);
	*height = gtk_widget_get_size(w, GTK_ORIENTATION_VERTICAL);
}

static void dock_screen_size(gint *width, gint *height)
{
	Display *dpy = dock_display();

	*width = DisplayWidth(dpy, DefaultScreen(dpy));
	*height = DisplayHeight(dpy, DefaultScreen(dpy));
}

void dock_get_widget_pos(GtkWidget *w, gint *x,gint *y)
{
	Window xwin = dock_window_xid(w);
	Window child;
	int tx, ty;

	if (xwin != None && gtk_widget_get_mapped(w) &&
	    XTranslateCoordinates(dock_display(), xwin,
				  gdk_x11_display_get_xrootwindow(gdk_display_get_default()),
				  0, 0, &tx, &ty, &child))
	{
		*x = tx;
		*y = ty;
		return;
	}
	*x = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "window_x"));
	*y = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "window_y"));
}

static gint docked_list_compare(DockedWindow *a, DockedWindow *b)
{
	return a->w != b->w;
}

typedef struct
{
	gint raw, delta, offset, best;
	gint min, max, position, screen_start;
	gboolean snapped;
} DragAxis;

static gint snap_result(DragAxis *axis)
{
	axis->snapped = axis->best != G_MAXINT &&
		(axis->delta || axis->best || axis->snapped);
	axis->offset = axis->snapped ? axis->best : 0;
	return CLAMP(axis->raw + axis->offset, axis->min, axis->max);
}

static gboolean snap_candidate(DragAxis *axis, gint gap, gboolean align)
{
	/* The pointer can cross the target between two motion events. */
	gint previous_gap = gap + axis->delta;
	gboolean held = axis->snapped && previous_gap == axis->offset;
	gboolean toward = axis->delta > 0 ? previous_gap > 0 :
			  axis->delta < 0 && previous_gap < 0;

	if (ABS(gap) >= (gint) cfg.snap_distance)
		return FALSE;
	if (gap && !held && !toward && !(align && !axis->delta))
		return FALSE;
	if (ABS(gap) < ABS(axis->best))
		axis->best = gap;
	return TRUE;
}

static void snap_edge(DragAxis *x, DragAxis *y, gint dx, gint dy,
		      gint w, gint h, gint other_w, gint other_h)
{
	gint sd = cfg.snap_distance;
	gboolean left, right;

	if (dy >= h + sd || dy + other_h <= -sd)
		return;
	left = snap_candidate(x, dx - w, FALSE);
	right = snap_candidate(x, dx + other_w, FALSE);
	if (left || right)
	{
		snap_candidate(y, dy, TRUE);
		snap_candidate(y, dy + other_h - h, TRUE);
	}
}

static void calc_snap_offset(GList *moving, GList *targets, DragAxis *x, DragAxis *y)
{
	gint screen_w, screen_h;
	if (!cfg.snap_windows || !cfg.snap_distance)
		return;
	dock_screen_size(&screen_w, &screen_h);
	for (GList *node = moving; node; node = node->next)
	{
		DockedWindow *dw = node->data;
		gint nx = x->raw + dw->offset_x, ny = y->raw + dw->offset_y;
		gint nw = dw->width, nh = dw->height;
		snap_candidate(x, x->screen_start - nx, FALSE);
		snap_candidate(y, y->screen_start - ny, FALSE);
		snap_candidate(x, screen_w - nx - nw, FALSE);
		snap_candidate(y, screen_h - ny - nh, FALSE);
		for (GList *target_node = targets; target_node; target_node = target_node->next)
		{
			DockedWindow *target = target_node->data;
			snap_edge(x, y, target->offset_x - nx, target->offset_y - ny,
				  nw, nh, target->width, target->height);
			snap_edge(y, x, target->offset_y - ny, target->offset_x - nx,
				  nh, nw, target->height, target->width);
		}
	}
}

static gboolean is_docked(gint a_x, gint a_y, gint a_w, gint a_h,
			  gint b_x, gint b_y, gint b_w, gint b_h)
{
	if(((a_x == b_x + b_w) || (a_x + a_w == b_x)) &&
	   (b_y + b_h >= a_y) && (b_y <= a_y + a_h))
		return TRUE;

	if(((a_y == b_y + b_h) || (a_y + a_h == b_y)) &&
	   (b_x >= a_x - b_w) && (b_x <= a_x + a_w))
		return TRUE;

	return FALSE;
}

static GList *get_docked_list(GList *dlist, GList *wlist, GtkWidget *w, gint init_off_x, gint init_off_y)
{
	DockedWindow *dwin = g_new(DockedWindow, 1);
	gint w_x, w_y, w_width, w_height;

	dlist = g_list_append(dlist, dwin);
	dock_get_widget_pos(w, &w_x, &w_y);
	dock_get_widget_size(w, &w_width, &w_height);
	*dwin = (DockedWindow) { w, init_off_x, init_off_y, w_width, w_height };
	for (GList *node = wlist; node; node = node->next)
	{
		DockedWindow temp = { .w = node->data };
		gint t_x, t_y, t_width, t_height;

		if (g_list_find_custom(dlist, &temp, (GCompareFunc)docked_list_compare))
			continue;
		dock_get_widget_pos(temp.w, &t_x, &t_y);
		dock_get_widget_size(temp.w, &t_width, &t_height);
		if (is_docked(w_x, w_y, w_width, w_height, t_x, t_y, t_width, t_height))
			dlist = get_docked_list(dlist, wlist, temp.w,
						init_off_x + t_x - w_x, init_off_y + t_y - w_y);
	}
	return dlist;
}

static gint drag_screen_top(GtkWidget *owner)
{
	GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(owner));
	GdkMonitor *monitor = gdk_display_get_monitor_at_surface(
		gdk_surface_get_display(surface), surface);
	GdkRectangle geometry, area;

	if (!GDK_IS_X11_MONITOR(monitor))
		return 0;
	gdk_monitor_get_geometry(monitor, &geometry);
	gdk_x11_monitor_get_workarea(monitor, &area);
	return geometry.y == 0 ? area.y * gdk_monitor_get_scale_factor(monitor) : 0;
}

static void drag_limits(GList *list, DragAxis *x, DragAxis *y)
{
	gint width, height;
	gint left = 0, top = 0, right = 0, bottom = 0;

	x->min = y->min = G_MININT;
	x->max = y->max = G_MAXINT;
	if (!list->next)
		return;
	for (GList *node = list; node; node = node->next)
	{
		DockedWindow *dw = node->data;

		if (!gtk_widget_get_mapped(dw->w))
			continue;
		left = MIN(left, dw->offset_x);
		top = MIN(top, dw->offset_y);
		right = MAX(right, dw->offset_x + dw->width);
		bottom = MAX(bottom, dw->offset_y + dw->height);
	}
	dock_screen_size(&width, &height);
	y->screen_start = drag_screen_top(((DockedWindow *) list->data)->w);
	/* Oversized groups can slide between their two flush positions. */
	x->min = MIN(-left, width - right);
	x->max = MAX(-left, width - right);
	y->min = MIN(y->screen_start - top, height - bottom);
	y->max = MAX(y->screen_start - top, height - bottom);
}

static void docked_list_move(GList *list, gint x, gint y)
{
	for (GList *node = list; node; node = node->next)
	{
		DockedWindow *dw = node->data;

		dock_set_uposition(dw->w, x + dw->offset_x, y + dw->offset_y);
	}
	XFlush(dock_display());
}

static GList *shade_move_list(GList *list, GtkWidget *widget, gint offset)
{
	gint x, y, w, h;
	GList *node;
	DockedWindow *dw;

	dock_get_widget_pos(widget, &x, &y);
	dock_get_widget_size(widget, &w, &h);

	for (node = list; node;)
	{
		gint dx, dy, dwidth, dheight;

		dw = node->data;
		dock_get_widget_pos(dw->w, &dx, &dy);
		dock_get_widget_size(dw->w, &dwidth, &dheight);
		if (is_docked(x, y, w, h, dx, dy, dwidth, dheight) &&
		    ((dx + dwidth) > x && dx < (x + w)))
		{
			list = g_list_remove_link(list, node);
			g_list_free_1(node);

			node = list = shade_move_list(list, dw->w, offset);
		}
		else
			node = g_list_next(node);
	}
	dock_set_uposition(widget, x, y + offset);
	return list;
}

static GList *find_shade_list(GtkWidget *widget, GList *winlist, GList *shade_list)
{
	gint x,y,w,h;
	gint dx, dy, dwidth, dheight;
	GList *node;

	dock_get_widget_pos(widget, &x, &y);
	dock_get_widget_size(widget, &w, &h);
	for(node = winlist; node; node = g_list_next(node))
	{
		DockedWindow *dw = node->data;
		if (g_list_find_custom(shade_list, dw, (GCompareFunc)docked_list_compare))
			continue;
		dock_get_widget_pos(dw->w, &dx, &dy);
		dock_get_widget_size(dw->w, &dwidth, &dheight);

		if (is_docked(x, y, w, h, dx, dy, dwidth, dheight) &&
		    ((dx + dwidth) > x && dx < (x + w)))
		{
			shade_list = g_list_append(shade_list, dw);
			shade_list = find_shade_list(dw->w, winlist, shade_list);
		}
	}
	return shade_list;
}

void dock_window_resize(GtkWidget *widget, int new_w, int new_h, int w, int h)
{
	Display *dpy = dock_display();
	Window xwin = dock_window_xid(widget);
	XSizeHints hints;

	if (xwin == None)
		return;

	memset(&hints, 0, sizeof(hints));
	hints.flags = PMinSize | PMaxSize;
	hints.min_width = MIN(w, new_w);
	hints.min_height = MIN(h, new_h);
	hints.max_width = MAX(w, new_w);
	hints.max_height = MAX(h, new_h);
	XSetWMNormalHints(dpy, xwin, &hints);
	XResizeWindow(dpy, xwin, new_w, new_h);
	hints.min_width = hints.max_width = new_w;
	hints.min_height = hints.max_height = new_h;
	XSetWMNormalHints(dpy, xwin, &hints);
}

void dock_shade(GList *window_list, GtkWidget *widget, gint new_h)
{
	gint x, y, w, h, off_y, orig_off_y;
	gint screen_w, screen_h;
	GList *node, *docked_list, *slist;
	DockedWindow *dw;

	dock_get_widget_pos(widget, &x, &y);
	dock_get_widget_size(widget, &w, &h);
	dock_screen_size(&screen_w, &screen_h);

	if (cfg.show_wm_decorations)
	{
		dock_window_resize(widget, w, new_h, w, h);
		return;
	}

	docked_list = get_docked_list(NULL, window_list, widget, 0, 0);
	slist = find_shade_list(widget, docked_list, NULL);

	off_y = new_h - h;
	do
	{
		orig_off_y = off_y;
		for (node = slist; node; node = g_list_next(node))
		{
			gint dx, dy, dwidth, dheight;

			dw = node->data;
			if (dw->w == widget)
				continue;
			dock_get_widget_pos(dw->w, &dx, &dy);
			dock_get_widget_size(dw->w, &dwidth, &dheight);
			if ((dy >= y) &&
			    ((dy + off_y + dheight) > screen_h))
				off_y -= (dy + off_y + dheight) - screen_h;
			else if ((dy >= y) &&
				 ((dy + dheight) == screen_h))
				off_y = 0;

			if (((dy >= y) && ((dy + off_y) < 0)))
				off_y -= dy + off_y;
			if ((dy < y) && ((dy + (off_y - (new_h - h))) < 0))
				off_y -= dy + (off_y - (new_h - h));
		}
	} while (orig_off_y != off_y);
	if (slist)
	{
		GList *mlist = g_list_copy(slist);

		for (node = mlist; node; node = g_list_next(node))
		{
			dw = node->data;
			if (dw->w == widget)
			{
				mlist = g_list_remove_link(mlist, node);
				g_list_free_1(node);
				break;
			}
		}
		for (node = mlist; node;)
		{
			GList *temp;
			gint dx, dy, dwidth, dheight;

			dw = node->data;

			dock_get_widget_pos(dw->w, &dx, &dy);
			dock_get_widget_size(dw->w, &dwidth,&dheight);
			if (is_docked(x, y, w, h, dx, dy, dwidth, dheight) &&
			    ((dx + dwidth) > x && dx < (x + w)))
			{
				mlist = g_list_remove_link(mlist, node);
				g_list_free_1(node);
				if (dy > y)
					temp = shade_move_list(mlist, dw->w, off_y);
				else if(off_y - (new_h - h) != 0)
					temp = shade_move_list(mlist, dw->w, off_y - (new_h - h));
				else
					temp = mlist;
				node = mlist = temp;
			}
			else
				node = g_list_next(node);
		}
		g_list_free(mlist);
	}
	g_list_free(slist);
	g_list_free_full(docked_list, g_free);
	dock_set_uposition(widget, x, y + off_y - (new_h - h));
	dock_window_resize(widget, w, new_h, w, h);
}

static GList *resize_move_list(GList *list, GtkWidget *widget, gint offset_x, gint offset_y)
{
	gint x, y, w, h;
	GList *node;
	DockedWindow *dw;

	dock_get_widget_pos(widget, &x, &y);
	dock_get_widget_size(widget, &w, &h);

	for(node = list; node;)
	{
		gint dx, dy, dwidth, dheight;
		dw = node->data;
		dock_get_widget_pos(dw->w, &dx, &dy);
		dock_get_widget_size(dw->w, &dwidth,&dheight);
		if(is_docked(x,y,w,h,dx,dy,dwidth,dheight))
		{

			list = g_list_remove_link(list, node);
			g_list_free_1(node);
			node = list = resize_move_list(list, dw->w, offset_x, offset_y);
		}
		else
			node = g_list_next(node);
	}
	dock_set_uposition(widget, x + offset_x, y + offset_y);
	return list;
}

static GList *resize_calc_offset(GList *list, GtkWidget *widget, gint offset_x, gint offset_y, gint *goffset_x, gint *goffset_y)
{
	gint x, y, w, h, screen_w, screen_h;
	GList *node;
	DockedWindow *dw;

	dock_get_widget_pos(widget, &x, &y);
	dock_get_widget_size(widget, &w, &h);
	dock_screen_size(&screen_w, &screen_h);

	for(node = list; node;)
	{
		gint dx, dy, dwidth, dheight;
		dw = node->data;
		dock_get_widget_pos(dw->w, &dx, &dy);
		dock_get_widget_size(dw->w, &dwidth,&dheight);
		if (is_docked(x, y, w, h, dx, dy, dwidth, dheight))
		{
			if (dx + offset_x + dwidth > screen_w)
			{
				offset_x -= dx + offset_x + dwidth - screen_w;
				(*goffset_x) -= dx + offset_x + dwidth - screen_w;
			}
			if (dy + offset_y + dheight > screen_h)
			{
				offset_y -= dy + offset_y + dheight - screen_h;
				(*goffset_y) -= dy + offset_y + dheight - screen_h;
			}
			list = g_list_remove_link(list, node);
			g_list_free_1(node);
			node = list = resize_calc_offset(list, dw->w, offset_x, offset_y, goffset_x, goffset_y);
		}
		else
			node = g_list_next(node);
	}
	return list;
}

void dock_resize(GList *window_list, GtkWidget *widget, gint new_w, gint new_h)
{
	gint x, y, w, h, dx, dy, dwidth, dheight;
	gint off_x, off_y, screen_w, screen_h;
	GList *list, *dlist = NULL, *tlist = NULL, *mlist = NULL, *node;
	DockedWindow *dw;

	dock_get_widget_pos(widget, &x, &y);
	dock_get_widget_size(widget, &w, &h);
	dock_screen_size(&screen_w, &screen_h);
	if (cfg.show_wm_decorations)
	{
		dock_window_resize(widget, new_w, new_h, w, h);
		return;
	}

	list = get_docked_list(NULL, window_list,widget,0,0);

	off_x = 0;
	off_y = 0;

	for (node = list; node; node = g_list_next(node))
	{
		dw = node->data;
		if(dw->w != widget)
		{
			dock_get_widget_pos(dw->w, &dx, &dy);
			dock_get_widget_size(dw->w, &dwidth,&dheight);
			if(is_docked(x, y, w, h, dx, dy, dwidth, dheight))
				dlist = g_list_append(dlist, dw);
			else
				mlist = g_list_append(mlist, dw);
		}
	}
	tlist = g_list_copy(mlist);
	for (node = dlist; node; node = g_list_next(node))
	{
		gint doff_x, doff_y;
		dw = node->data;
		dock_get_widget_pos(dw->w, &dx, &dy);
		dock_get_widget_size(dw->w, &dwidth,&dheight);
		if (dx - x - w == 0)
			doff_x = (x + off_x + new_w) - dx;
		else
			doff_x = (x + off_x + (dx - x)) - dx;

		if (dy - y - h == 0)
			doff_y = (y + off_y + new_h) - dy;
		else
			doff_y = (y + off_y + (dy - y)) - dy;

		if (dx + doff_x + dwidth > screen_w)
		{
			off_x -= dx + doff_x + dwidth - screen_w;
			doff_x -= dx + doff_x + dwidth - screen_w;
		}
		if (dy + doff_y + dheight > screen_h)
		{
			off_y -= dy + doff_y + dheight - screen_h;
			doff_y -= dy + doff_y + dheight - screen_h;
		}
		tlist = resize_calc_offset(tlist, dw->w, doff_x, doff_y, &off_x, &off_y);
	}
	if((x + off_x + new_w) > screen_w)
		off_x -= x + off_x + new_w - screen_w;
	if((y + off_y + new_h) > screen_h)
		off_y -= y + off_y + new_h - screen_h;

	g_list_free(tlist);
	for(node = dlist; node; node = g_list_next(node))
	{
		gint doff_x, doff_y;
		dw = node->data;
		dock_get_widget_pos(dw->w, &dx, &dy);
		if(dx - x - w == 0)
			doff_x = (x + off_x + new_w) - dx;
		else
			doff_x = (x + off_x + (dx - x)) - dx;

		if(dy - y - h == 0)
			doff_y = (y + off_y + new_h) - dy;
		else
			doff_y = (y + off_y + (dy - y)) - dy;
		mlist = resize_move_list(mlist, dw->w, doff_x, doff_y);
		dock_set_uposition(dw->w, dx + doff_x, dy + doff_y);
	}

	dock_set_uposition(widget, x + off_x, y + off_y);
	dock_window_resize(widget, new_w, new_h, w, h);
}

typedef struct
{
	GtkWidget *owner;
	GList *moving, *targets;
	gint offset_x, offset_y;
	DragAxis x, y;
} DockMove;

static DockMove move;
static DockMoveEndCb move_end_cb;

void dock_set_move_end_callback(DockMoveEndCb cb)
{
	move_end_cb = cb;
}

static void clear_move(void)
{
	g_list_free_full(move.moving, g_free);
	g_list_free_full(move.targets, g_free);
	move = (DockMove) { 0 };
}

static void cancel_move(void)
{
	GtkWidget *owner = move.owner;

	clear_move();
	if (owner && move_end_cb)
		move_end_cb(owner, TRUE);
}

void dock_cancel_move(void)
{
	cancel_move();
}

static gboolean root_pos(GtkWidget *w, WidgetEvent *event, gint *x, gint *y)
{
	Window root, child;
	int root_x, root_y, win_x, win_y;
	unsigned int mask;

	if (event && (event->x_root != 0 || event->y_root != 0))
	{
		*x = (gint) event->x_root;
		*y = (gint) event->y_root;
		return TRUE;
	}
	if (!XQueryPointer(dock_display(), dock_window_xid(w), &root,
			   &child, &root_x, &root_y, &win_x, &win_y, &mask))
		return FALSE;
	*x = root_x;
	*y = root_y;
	return TRUE;
}

void dock_move_press(GList *window_list, GtkWidget *w, WidgetEvent *event,
		     gboolean move_list)
{
	Window xwin = dock_window_xid(w);
	gint wx, wy, px, py;
	cancel_move();
	if (cfg.show_wm_decorations || xwin == None)
		return;
	XRaiseWindow(dock_display(), xwin);
	dock_get_widget_pos(w, &wx, &wy);
	if (!root_pos(w, event, &px, &py))
		return;
	move.owner = w;
	move.offset_x = px - wx;
	move.offset_y = py - wy;
	move.x.position = move.x.raw = wx;
	move.y.position = move.y.raw = wy;
	move.moving = get_docked_list(NULL, move_list ? window_list : NULL, w, 0, 0);
	for (GList *node = window_list; node; node = node->next)
	{
		GtkWidget *target_window = node->data;
		DockedWindow *target;
		if (!gtk_widget_get_mapped(target_window) || dock_is_moving(target_window))
			continue;
		target = g_new(DockedWindow, 1);
		*target = (DockedWindow) { target_window };
		dock_get_widget_pos(target_window, &target->offset_x, &target->offset_y);
		dock_get_widget_size(target_window, &target->width, &target->height);
		move.targets = g_list_append(move.targets, target);
	}
	drag_limits(move.moving, &move.x, &move.y);
}

void dock_move_motion(GtkWidget *w, WidgetEvent *event)
{
	gint x, y, root_x, root_y;
	if (!dock_is_moving(w))
		return;
	if (!(event->state & GDK_BUTTON1_MASK))
	{
		cancel_move();
		return;
	}
	if (!root_pos(w, event, &root_x, &root_y))
		return;
	x = root_x - move.offset_x;
	y = root_y - move.offset_y;
	if (x == move.x.raw && y == move.y.raw)
		return;
	move.x.delta = x - move.x.raw;
	move.y.delta = y - move.y.raw;
	move.x.raw = x;
	move.y.raw = y;
	move.x.best = move.y.best = G_MAXINT;
	calc_snap_offset(move.moving, move.targets, &move.x, &move.y);
	x = snap_result(&move.x);
	y = snap_result(&move.y);
	if (x == move.x.position && y == move.y.position)
		return;
	move.x.position = x;
	move.y.position = y;
	docked_list_move(move.moving, x, y);
}

void dock_move_release(GtkWidget *w)
{
	GtkWidget *owner;

	if (!dock_is_moving(w))
		return;
	owner = move.owner;
	clear_move();
	if (move_end_cb)
		move_end_cb(owner, FALSE);
}

void dock_move_cancel(GtkWidget *w, gpointer data)
{
	(void) data;
	(void) w;
	cancel_move();
}

gboolean dock_is_moving(GtkWidget *w)
{
	DockedWindow participant = { .w = w };

	return g_list_find_custom(move.moving, &participant,
				  (GCompareFunc) docked_list_compare) != NULL;
}

static void dock_unmap(GtkWidget *w, gpointer data)
{
	(void) data;
	if (dock_is_moving(w))
		cancel_move();
}

GList *dock_add_window(GList *list, GtkWidget *w)
{
	g_signal_connect(w, "unmap", G_CALLBACK(dock_unmap), NULL);
	return g_list_append(list, w);
}

GList *dock_remove_window(GList *list, GtkWidget *w)
{
	if (dock_is_moving(w))
		cancel_move();
	g_signal_handlers_disconnect_by_func(w, dock_unmap, NULL);
	return g_list_remove(list, w);
}

static void dock_move_on_map(GtkWidget *w, gpointer data)
{
	Window xwin = dock_window_xid(w);
	gint x, y;

	g_signal_handlers_disconnect_by_func(w, dock_move_on_map, NULL);
	x = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "window_x"));
	y = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "window_y"));
	if (xwin == None)
		return;
	XMoveWindow(dock_display(), xwin, x, y);
}

void dock_set_uposition(GtkWidget *w, gint x, gint y)
{
	Window xwin = dock_window_xid(w);

	g_object_set_data(G_OBJECT(w), "window_x", GINT_TO_POINTER(x));
	g_object_set_data(G_OBJECT(w), "window_y", GINT_TO_POINTER(y));

	if (xwin != None)
		XMoveWindow(dock_display(), xwin, x, y);
	else
		g_signal_connect(w, "map", G_CALLBACK(dock_move_on_map), NULL);
}
