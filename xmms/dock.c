#include "xmms.h"
#include <X11/extensions/shape.h>

typedef struct
{
	GtkWidget *w;
	gint offset_x, offset_y;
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
	if (a->w == b->w)
		return 0;
	return 1;
}

static gboolean snaps_toward(gint pos, gint target, gint delta) { return delta != 0 && pos != target && ((target > pos) == (delta > 0)); }

static void snap_edge(gint *x, gint *y, gint w, gint h, gint bx, gint by, gint bw, gint bh, gint dx, gint dy)
{
	gint sd = cfg.snap_distance;

	if ((*x + w > bx - sd) && (*x + w < bx + sd) && (*y > by - h - sd) && (*y < by + bh + sd) && snaps_toward(*x, bx - w, dx))
	{
		*x = bx - w;
		if ((*y > by - sd) && (*y < by + sd) && snaps_toward(*y, by, dy))
			*y = by;
		if ((*y + h > by + bh - sd) && (*y + h < by + bh + sd) && snaps_toward(*y, by + bh - h, dy))
			*y = by + bh - h;
	}
	if ((*x > bx + bw - sd) && (*x < bx + bw + sd) && (*y > by - h - sd) && (*y < by + bh + sd) && snaps_toward(*x, bx + bw, dx))
	{
		*x = bx + bw;
		if ((*y > by - sd) && (*y < by + sd) && snaps_toward(*y, by, dy))
			*y = by;
		if ((*y + h > by + bh - sd) && (*y + h < by + bh +sd) && snaps_toward(*y, by + bh - h, dy))
			*y = by + bh - h;
	}
}

static void snap(gint *x,gint *y,gint w, gint h, gint bx, gint by, gint bw, gint bh, gint dx, gint dy)
{
	snap_edge(x,y,w,h,bx,by,bw,bh,dx,dy);
	snap_edge(y,x,h,w,by,bx,bh,bw,dy,dx);
}

static void calc_snap_offset(GList *dlist, GList *wlist, gint x, gint y,gint *off_x, gint *off_y, gint dx, gint dy)
{
	gint nx,ny,nw,nh,sx,sy,sw,sh;
	gint screen_w, screen_h;
	GtkWidget *w;
	GList *dnode,*wnode;
	DockedWindow temp,*dw;

	*off_x = 0;
	*off_y = 0;

	if (!cfg.snap_windows)
		return;

	dock_screen_size(&screen_w, &screen_h);

	for (dnode = dlist; dnode; dnode = g_list_next(dnode))
	{
		dw = dnode->data;
		dock_get_widget_size(dw->w, &nw, &nh);

		nx = dw->offset_x + *off_x + x;
		ny = dw->offset_y + *off_y + y;

		if (abs(nx) < cfg.snap_distance && snaps_toward(nx, 0, dx))
			*off_x -= nx;
		if (abs(ny) < cfg.snap_distance && snaps_toward(ny, 0, dy))
			*off_y -= ny;
		if (abs(nx + nw - screen_w) < cfg.snap_distance &&
		    snaps_toward(nx, screen_w - nw, dx))
			*off_x -= nx + nw - screen_w;
		if (abs(ny + nh - screen_h) < cfg.snap_distance &&
		    snaps_toward(ny, screen_h - nh, dy))
			*off_y -= ny + nh - screen_h;

		for (wnode = wlist; wnode; wnode = g_list_next(wnode))
		{
			temp.w = wnode->data;
			if (g_list_find_custom(dlist, &temp, (GCompareFunc)docked_list_compare))
				continue;

			w = GTK_WIDGET(wnode->data);
			dock_get_widget_pos(w, &sx, &sy);
			dock_get_widget_size(w, &sw, &sh);

			nx = dw->offset_x + *off_x + x;
			ny = dw->offset_y + *off_y + y;

			snap(&nx, &ny, nw, nh, sx, sy, sw, sh, dx, dy);

			*off_x += nx - (dw->offset_x + *off_x + x);
			*off_y += ny - (dw->offset_y + *off_y + y);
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
	GList *node;
	DockedWindow *dwin, temp;
	gint w_x, w_y, w_width, w_height;
	gint t_x, t_y, t_width, t_height;

	dock_get_widget_pos(w, &w_x, &w_y);
	dock_get_widget_size(w, &w_width, &w_height);
	if (!dlist)
	{
		DockedWindow *dwin = g_new0(DockedWindow, 1);
		dwin->w = w;
		dlist = g_list_append(dlist,dwin);
	}

	for (node = wlist; node; node = g_list_next(node))
	{
		temp.w = node->data;
		if (g_list_find_custom(dlist, &temp, (GCompareFunc)docked_list_compare))
			continue;

		dock_get_widget_pos(GTK_WIDGET(node->data), &t_x, &t_y);
		dock_get_widget_size(GTK_WIDGET(node->data), &t_width, &t_height);
		if (is_docked(w_x, w_y, w_width, w_height, t_x, t_y, t_width, t_height))
		{
			dwin = g_malloc(sizeof(DockedWindow));
			dwin->w = node->data;

			dwin->offset_x = t_x - w_x + init_off_x;
			dwin->offset_y = t_y - w_y + init_off_y;

			dlist = g_list_append(dlist, dwin);

			dlist = get_docked_list(dlist, wlist, dwin->w, dwin->offset_x, dwin->offset_y);
		}
	}
	return dlist;
}

static void free_docked_list(GList *dlist)
{
	GList *node;

	for(node = dlist; node; node = g_list_next(node))
		g_free(node->data);
	g_list_free(dlist);
}

static void docked_list_move(GList *list, gint x, gint y)
{
	GList *node;
	DockedWindow *dw;

	for (node = list; node; node = g_list_next(node))
	{
		dw = node->data;
		dock_set_uposition(dw->w, x + dw->offset_x, y + dw->offset_y);
		XFlush(dock_display());
	}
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

static void dock_window_resize(GtkWidget *widget, int new_w, int new_h, int w, int h)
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
	gint x,y,w,h;
	GList *node;
	DockedWindow *dw;

	dock_get_widget_pos(widget,&x,&y);
	dock_get_widget_size(widget, &w,&h);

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
	gint x, y, w, h;
	gint screen_w, screen_h;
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
	gint x, y, w, h;
	gint dx, dy, dwidth, dheight;
	gint off_x, off_y;
	gint screen_w, screen_h;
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
	GList *windows, *moving;
	gint offset_x, offset_y;
	gint last_x, last_y;
} DockMove;

static DockMove move;

static void cancel_move(void) { g_list_free_full(move.moving, g_free); move = (DockMove) { 0 }; }

static gboolean root_pos(GtkWidget *w, WidgetEvent *event, gint *x, gint *y)
{
	Window root, child;
	int root_x, root_y, win_x, win_y;
	unsigned int mask;

	if (event && (event->x_root != 0 || event->y_root != 0)) {
		*x = (gint) event->x_root; *y = (gint) event->y_root;
		return TRUE;
	}
	if (!XQueryPointer(dock_display(), dock_window_xid(w), &root, &child, &root_x, &root_y, &win_x, &win_y, &mask))
		return FALSE;
	*x = root_x; *y = root_y;
	return TRUE;
}

void dock_move_press(GList *window_list, GtkWidget *w, WidgetEvent *event, gboolean move_list)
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
	move.windows = window_list;
	move.offset_x = px - wx; move.offset_y = py - wy;
	move.last_x = wx; move.last_y = wy;
	if (move_list)
		move.moving = get_docked_list(NULL, window_list, w, 0, 0);
	else
	{
		DockedWindow *dwin = g_new0(DockedWindow, 1);
		dwin->w = w;
		move.moving = g_list_append(NULL, dwin);
	}
}

void dock_move_motion(GtkWidget *w, WidgetEvent *event)
{
	gint offset_x, offset_y, x, y, dx, dy, root_x, root_y;
	if (!dock_is_moving(w))
		return;
	if (!(event->state & GDK_BUTTON1_MASK)) {
		cancel_move();
		return;
	}
	if (!root_pos(w, event, &root_x, &root_y))
		return;
	x = root_x - move.offset_x;
	y = root_y - move.offset_y;
	dx = x - move.last_x;
	dy = y - move.last_y;
	calc_snap_offset(move.moving, move.windows, x, y, &offset_x, &offset_y, dx, dy);
	move.last_x = x;
	move.last_y = y;
	docked_list_move(move.moving, x + offset_x, y + offset_y);
}

void dock_move_release(GtkWidget *w) { if (dock_is_moving(w)) cancel_move(); }

void dock_move_cancel(GtkWidget *w, gpointer data) { (void) data; dock_move_release(w); }gboolean dock_is_moving(GtkWidget *w)
{
	return w && move.owner == w;
}

static void dock_unmap(GtkWidget *w, gpointer data)
{
	DockedWindow participant = { .w = w };

	(void) data;
	if (g_list_find_custom(move.moving, &participant, (GCompareFunc) docked_list_compare))
		cancel_move();
}

GList *dock_add_window(GList *list, GtkWidget *w)
{
	g_signal_connect(w, "unmap", G_CALLBACK(dock_unmap), NULL);
	return g_list_append(list, w);
}

GList *dock_remove_window(GList *list, GtkWidget *w)
{
	GList *node;

	if (w == move.owner) cancel_move();
	for (node = move.moving; node; node = node->next)
		if (((DockedWindow *) node->data)->w == w) { cancel_move(); break; }
	g_signal_handlers_disconnect_by_func(w, dock_unmap, NULL); return g_list_remove(list, w);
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

#ifdef G_WORDS_BIGENDIAN
#define DOCK_A1_SET(row, x)	(((row)[(x) >> 3] >> (7 - ((x) & 7))) & 1)
#else
#define DOCK_A1_SET(row, x)	(((row)[(x) >> 3] >> ((x) & 7)) & 1)
#endif

void dock_apply_shape_mask(GtkWidget *w, cairo_surface_t *mask)
{
	Display *dpy = dock_display();
	Window xwin = dock_window_xid(w);
	GArray *rects;
	guchar *data;
	gint width, height, stride, x, y, i;

	if (w == NULL || xwin == None || !mask)
		return;

	cairo_surface_flush(mask);
	data = cairo_image_surface_get_data(mask);
	stride = cairo_image_surface_get_stride(mask);
	width = cairo_image_surface_get_width(mask);
	height = cairo_image_surface_get_height(mask);
	if (!data || width <= 0 || height <= 0)
		return;

	rects = g_array_new(FALSE, FALSE, sizeof(XRectangle));
	for (y = 0; y < height; y++)
	{
		const guchar *row = data + y * stride;

		x = 0;
		while (x < width)
		{
			gint start;

			while (x < width && !DOCK_A1_SET(row, x))
				x++;
			start = x;
			while (x < width && DOCK_A1_SET(row, x))
				x++;
			if (x > start)
			{
				XRectangle rect;

				rect.x = start;
				rect.y = y;
				rect.width = x - start;
				rect.height = 1;
				g_array_append_val(rects, rect);
			}
		}
	}

	for (i = 0; i < (gint) rects->len; i += 8192)
	{
		XShapeCombineRectangles(dpy, xwin, ShapeBounding, 0, 0,
					 (XRectangle *) rects->data + i,
					 MIN(8192, (gint) rects->len - i),
					 i ? ShapeUnion : ShapeSet,
					 Unsorted);
	}

	g_array_free(rects, TRUE);
}
