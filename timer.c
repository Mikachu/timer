#include <stdio.h>
#include <gtk/gtk.h>
#include <glib.h>
#include <sys/utsname.h>
#include <string.h>
#include <stdlib.h>

/* nicer gtk interface */
#include "gtkunion.h"

/* dockapp stuff */
#include <gdk/gdk.h>
#include <gdk/gdkx.h>
#include <X11/Xlib.h>
#include <X11/extensions/shape.h>
#include "pixmaps/break.xpm"
#include "pixmaps/idle.xpm"

typedef enum {
  IDLE,
  BREAK,
  NUMICONS
} Break;

typedef struct timer {
  Plug dockchild;
  GdkWindow *gdkdockapp;
  Gtkwindow dialog;
  Entry entry;
  Image image;
  GdkPixmap *pixmap[NUMICONS];
  GdkBitmap *bitmap[NUMICONS];
  Break breaktime;
  GTimeVal delay;
} *Timer;

static GList *timers;

static Timer add_timer();
static gboolean remove_timer(Timer t);
static void set_icon_state(Timer t, Break on);
static gboolean break_timeout(Timer t);
static void reset_break(Timer t);
static gboolean set_delay(Gtkwindow dialog, GdkEvent *event, Timer t);
static void show_delay_dialog(Timer t);
static gboolean handle_dock_event(Plug dockchild, GdkEventButton *event, Timer t);
static Timer create_icon(/*int argc, char *argv[]*/);
static void destroy_icon(Timer t);

static Timer add_timer()
{
  Timer t;

  t = create_icon();
  timers = g_list_prepend(timers, t);
  show_delay_dialog(t);
}

static gboolean remove_timer(Timer t)
{
  while (g_source_remove_by_user_data(t));
  timers = g_list_remove(timers, t);
  destroy_icon(t);

  if (!timers)
    gtk_main_quit();
}

static void set_icon_state(Timer t, Break on)
{
  t->breaktime = on;
  gtk_image_set_from_pixmap(t->image.i, t->pixmap[on], NULL);
  gdk_window_shape_combine_mask(t->gdkdockapp, t->bitmap[on], 0, 0);
}

static void draw_time_left(Timer t, guint seconds)
{
  set_icon_state(t, IDLE);
}

static gboolean break_timeout(Timer t)
{
  GTimeVal now;

  g_get_current_time(&now);
  if (now.tv_sec < t->delay.tv_sec) {
    draw_time_left(t, t->delay.tv_sec - now.tv_sec);
    return TRUE;
  }
  set_icon_state(t, BREAK);
  /* Don't repeat timeout */
  return FALSE;
}

static void reset_break(Timer t)
{
  if (t->breaktime == BREAK)
    set_icon_state(t, IDLE);
  while (g_source_remove_by_user_data(t));
  g_timeout_add_seconds(1, (GSourceFunc)break_timeout, t);
}

static gboolean set_delay(Gtkwindow dialog, GdkEvent *event, Timer t)
{
  Entry entry = t->entry;
  gint delay;
  delay = atoi(gtk_entry_get_text(entry.e));
  if (!delay)
    remove_timer(t);
  if (dialog.w)
    gtk_widget_hide(dialog.w);
  g_get_current_time(&t->delay);
  g_time_val_add(&t->delay, delay*G_USEC_PER_SEC);
  reset_break(t);
}

static void show_delay_dialog(Timer t)
{
  Gtkwindow dialog = t->dialog;

  if (!dialog.w) {
    dialog.w = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(dialog.d, "Timer");
    gtk_window_set_position(dialog.d, GTK_WIN_POS_CENTER);

    t->entry.w = gtk_entry_new();

    gtk_container_add(dialog.c, t->entry.w);

    g_signal_connect(dialog.o, "delete-event", G_CALLBACK(set_delay), t);
  }

  gtk_widget_show_all(dialog.w);
}

static gboolean handle_dock_event(Plug dockchild, GdkEventButton *event, Timer t)
{
  if (event->button == 1) {
    reset_break(t);
    return TRUE;
  } else if (event->button == 3) {
    show_delay_dialog(t);
  } else if (event->button == 2) {
    add_timer();
  }

  return FALSE;
}

/* I'm sorry if this code offends anyone :) */
static Timer create_icon(/*int argc, char *argv[]*/)
{
  Window dockapp;
  XWMHints *wm_hints;

  g_assert( idle_xpm[0][0] == '6' &&  idle_xpm[0][1] == '4' &&
            idle_xpm[0][3] == '2' &&  idle_xpm[0][4] == '4' &&
           break_xpm[0][0] == '6' && break_xpm[0][1] == '4' &&
           break_xpm[0][3] == '2' && break_xpm[0][4] == '4' &&
           "Size of pixmaps are wrong, should be 64x24.");

  Timer t = g_new0(struct timer, 1);

  dockapp = XCreateSimpleWindow(GDK_DISPLAY(), GDK_ROOT_WINDOW(), 0, 0, 64, 24, 0, 0, 0);
  wm_hints = XAllocWMHints();
  wm_hints->initial_state = WithdrawnState;
  wm_hints->icon_window = dockapp;
  wm_hints->window_group = dockapp;
  wm_hints->flags = StateHint | IconWindowHint;
  XSetWMHints(GDK_DISPLAY(), dockapp, wm_hints);
  XFree(wm_hints);
  //XSetCommand(GDK_DISPLAY(), dockapp, argv, argc);

  t->gdkdockapp = gdk_window_foreign_new(dockapp);

  t->dockchild.w = gtk_plug_new(0);
  gtk_widget_add_events(t->dockchild.w, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK);
  g_signal_connect(t->dockchild.w, "button-release-event", G_CALLBACK(handle_dock_event), t);
  gtk_window_set_default_size(t->dockchild.d, 64, 24);

  gtk_widget_realize(t->dockchild.w);

  t->pixmap[IDLE]  = gdk_pixmap_create_from_xpm_d(t->dockchild.w->window, &t->bitmap[IDLE],  NULL, idle_xpm);
  t->pixmap[BREAK] = gdk_pixmap_create_from_xpm_d(t->dockchild.w->window, &t->bitmap[BREAK], NULL, break_xpm);

  t->image.w = gtk_image_new();
  set_icon_state(t, IDLE);
  gtk_container_add(t->dockchild.c, t->image.w);

  gtk_widget_show_all(t->dockchild.w);

  gdk_window_reparent(t->dockchild.w->window, t->gdkdockapp, 0, 0);
  gdk_window_show_unraised(t->dockchild.w->window);
  /* can't use gdk for this final map, or it will clear my carefully set dockapp hints */
  XMapWindow(GDK_DISPLAY(), dockapp);

  return t;
}

static void destroy_icon(Timer t)
{
  gdk_window_hide(t->gdkdockapp);
#warning crazy leaks here
}

int main(int argc, char *argv[])
{
  Timer t;

  gtk_init(&argc, &argv);

  add_timer();

  gtk_main();

  return 0;
}

