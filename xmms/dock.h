#ifndef DOCK_H
#define DOCK_H

void dock_set_uposition(GtkWidget *widget, gint x, gint y);
GList *dock_add_window(GList *window_list, GtkWidget *window);
GList *dock_remove_window(GList *window_list, GtkWidget *window);
void dock_move_press(GList *window_list, GtkWidget *w, WidgetEvent *event, gboolean move_list);
void dock_move_motion(GtkWidget *w,WidgetEvent *event);
void dock_move_release(GtkWidget *w);
void dock_move_cancel(GtkWidget *w, gpointer data);
void dock_get_widget_pos(GtkWidget *w, gint *x,gint *y);
void dock_get_widget_size(GtkWidget *w, gint *width, gint *height);
gboolean dock_is_moving(GtkWidget *w);
void dock_cancel_move(void);
typedef void (*DockMoveEndCb)(GtkWidget *w, gboolean cancelled);
void dock_set_move_end_callback(DockMoveEndCb cb);
void dock_shade(GList *window_list, GtkWidget *widget, gint new_h);
void dock_resize(GList *window_list, GtkWidget *w, gint new_w, gint new_h);
void dock_window_resize(GtkWidget *widget, int new_w, int new_h,
			int w, int h);
void dock_resize_widget(GtkWidget *w, gint new_w, gint new_h);
void dock_apply_shape_mask(GtkWidget *widget, cairo_surface_t *mask);

#endif
