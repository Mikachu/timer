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
#include "pixmaps/idle.xbm"

typedef struct timer {
  Plug dockchild;
  GdkWindow *gdkdockapp;
  Gtkwindow dialog;
  Entry entry;
  Entry note;
  Label label;
  GTimeVal delay;
  gint color[4];
  gboolean expired;
} *Timer;

static GList *timers;
static GdkBitmap *bitmap;
static int argc;
static char **argv;

static Timer add_timer(gint delay, gchar *note);
static gboolean remove_timer(Timer t);
static void draw_time_left(Timer t, gint seconds, gboolean expired);
static gint get_time_left(Timer t);
static gboolean timer_timeout(Timer t);
static gint parse_num(const gchar *string);
static void set_delay(gint delay, Timer t);
static gboolean set_delay_deletecb(Gtkwindow dialog, GdkEvent *event, Timer t);
static gboolean set_delay_entrycb(gpointer data, Timer t);
static void show_delay_dialog(Timer t);
static void set_random_color(Timer t, gboolean temporary);
static void restore_color(Timer t);
static gboolean handle_dock_button_event(Plug dockchild, GdkEventButton *event, Timer t);
static gboolean handle_dock_scroll_event(Plug dockchild, GdkEventScroll *event, Timer t);
static Timer create_icon();
static void destroy_icon(Timer t);

static Timer add_timer(gint delay, gchar *note)
{
  Timer t;

  t = create_icon();
  timers = g_list_prepend(timers, t);

  if (note)
    gtk_widget_set_tooltip_text(t->label.w, note);

  if (delay > 0)
    set_delay(delay, t);
  else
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

static void draw_time_left(Timer t, gint seconds, gboolean expired)
{
  gchar buf[9] = "-";

  if (seconds > 3600)
    g_snprintf(buf+expired, 8, "%dh%dm", seconds/3600, (seconds%3600)/60);
  else if (seconds > 60)
    g_snprintf(buf+expired, 8, "%d:%02d", seconds/60, seconds%60);
  else
    g_snprintf(buf+expired, 8, "%d", seconds);
  gtk_label_set_text(t->label.l, buf);
}

static gint get_time_left(Timer t)
{
  GTimeVal now;

  g_get_current_time(&now);

  return t->delay.tv_sec - now.tv_sec;
}

static gboolean timer_timeout(Timer t)
{
  gint timeleft = get_time_left(t);

  if (timeleft > 0) {
    draw_time_left(t, timeleft, 0);
    return TRUE;
  }
  if (!t->expired) {
    t->expired = TRUE;
  }
  if (timeleft & 1) {
    draw_time_left(t, -timeleft, 1);
  } else {
    gchar *tip = gtk_widget_get_tooltip_text(t->label.w);
    if (tip) {
      gtk_label_set_text(t->label.l, tip);
      g_free(tip);
    } else {
      draw_time_left(t, -timeleft, 1);
    }
  }

  set_random_color(t, TRUE);
  if (t->expired++ < 6)
    gdk_beep();

  return TRUE;
}

static gint parse_num(const gchar *string_in)
{
  gint number = 0;
  gchar *string = (gchar *)string_in;

  for (;;) {
    gint num_part;
    num_part = strtol(string, &string, 10);
    if (*string == 'm')
      num_part *= 60;
    else if (*string == 'h')
      num_part *= 3600;
    else if (*string == 'r')
      num_part *= 60 * 8; // 1 original resin in genshin impact :)
    else if (*string == 'c')
      num_part *= 60 * 8 * 40; // keep this at 40 for hysterical resins
    else if (*string == 'g')
      num_part *= 60 * 8 * 60; // 1 condensed resin in genshin impact after increase
    number += num_part;
    if (*string == '\0')
      break;
    string++;
  }
  return number;
}

static void set_delay(gint delay, Timer t)
{
  if (!delay) {
    remove_timer(t);
    return;
  }
  g_get_current_time(&t->delay);
  t->delay.tv_sec += delay;
  t->expired = FALSE;
  while (g_source_remove_by_user_data(t));
  g_timeout_add_seconds(1, (GSourceFunc)timer_timeout, t);
  restore_color(t);
  timer_timeout(t);
}

static gboolean set_delay_deletecb(Gtkwindow dialog, GdkEvent *event, Timer t)
{
  gint delay;
  delay = parse_num(gtk_entry_get_text(t->entry.e));
  if (dialog.w)
    gtk_widget_hide(dialog.w);
  gtk_widget_set_tooltip_text(t->label.w, gtk_entry_get_text(t->note.e));
  set_delay(delay, t);

  return TRUE;
}

static gboolean set_delay_entrycb(gpointer data, Timer t)
{
  return set_delay_deletecb(t->dialog, NULL, t);
}

static void show_delay_dialog(Timer t)
{
  if (!t->dialog.w) {
    VBox vbox;
    Label l;

    t->dialog.w = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(t->dialog.d, "Timer");
    gtk_window_set_position(t->dialog.d, GTK_WIN_POS_CENTER);

    t->entry.w = gtk_entry_new();
    t->note.w = gtk_entry_new();
    vbox.w = gtk_vbox_new(TRUE, 5);
    l.w = gtk_label_new("Time:");

    gtk_container_add(t->dialog.c, vbox.w);

    gtk_container_add(vbox.c, l.w);
    gtk_container_add(vbox.c, t->entry.w);

    l.w = gtk_label_new("Note:");
    gtk_container_add(vbox.c, l.w);
    gtk_container_add(vbox.c, t->note.w);
    gchar *tip = gtk_widget_get_tooltip_text(t->label.w);
    if (tip) {
      gtk_entry_set_text(t->note.e, tip);
      g_free(tip);
    }

    g_signal_connect(t->dialog.o, "delete-event", G_CALLBACK(set_delay_deletecb), t);
    g_signal_connect(t->entry.o, "activate", G_CALLBACK(set_delay_entrycb), t);
    g_signal_connect(t->note.o, "activate", G_CALLBACK(set_delay_entrycb), t);
  }

  if (gtk_widget_get_mapped(t->dialog.w)) {
    remove_timer(t);
    return;
  }
  else {
    gchar *str;
    gint seconds;

    seconds = get_time_left(t);
    if (seconds > 0)
      str = g_strdup_printf("%i", seconds);
    else
      str = g_strdup("");

    gtk_entry_set_text(t->entry.e, str);
    g_free(str);

    gtk_widget_grab_focus(t->entry.w);
    while (g_source_remove_by_user_data(t));
  }
  gtk_widget_show_all(t->dialog.w);
}

static void set_random_color(Timer t, gboolean temporary)
{
  gint c[4] = {0};
  for (gint i = 0; i < 3; i++) {
    c[i] = g_random_int_range(0, 65535);
    c[3] += c[i];
  }
  c[3] = c[3] > 3*65535/2 ? 0 : 65535;

  gtk_widget_modify_bg(t->dockchild.w, GTK_STATE_NORMAL, &(GdkColor){0, c[0], c[1], c[2]});
  gtk_widget_modify_fg(t->label.w, GTK_STATE_NORMAL, &(GdkColor){0, c[3], c[3], c[3]});

  if (temporary)
    return;

  t->color[0] = c[0];
  t->color[1] = c[1];
  t->color[2] = c[2];
  t->color[3] = c[3];
}

static void restore_color(Timer t)
{
  gint *c = t->color;
  gtk_widget_modify_bg(t->dockchild.w, GTK_STATE_NORMAL, &(GdkColor){0, c[0], c[1], c[2]});
  gtk_widget_modify_fg(t->label.w, GTK_STATE_NORMAL, &(GdkColor){0, c[3], c[3], c[3]});
}

static gboolean handle_dock_button_event(Plug dockchild, GdkEventButton *event, Timer t)
{
  if (event->button == 1) {
    if (t->expired || get_time_left(t) < 5)
      remove_timer(t);
    return TRUE;
  } else if (event->button == 3) {
    show_delay_dialog(t);
  } else if (event->button == 2) {
    add_timer(0, NULL);
  }

  return FALSE;
}

static gboolean handle_dock_scroll_event(Plug dockchild, GdkEventScroll *event, Timer t)
{
  if (event->direction == GDK_SCROLL_UP || event->direction == GDK_SCROLL_DOWN) {
    set_random_color(t, FALSE);
  }

  return FALSE;
}
/* I'm sorry if this code offends anyone :) */
static Timer create_icon(/*int argc, char *argv[]*/)
{
  Window dockapp;
  XWMHints *wm_hints;

  Timer t = g_slice_new0(struct timer);

  dockapp = XCreateSimpleWindow(GDK_DISPLAY(), GDK_ROOT_WINDOW(), 0, 0, 64, 24, 0, 0, 0);
  wm_hints = XAllocWMHints();
  wm_hints->initial_state = WithdrawnState;
  wm_hints->icon_window = dockapp;
  wm_hints->window_group = dockapp;
  wm_hints->flags = StateHint | IconWindowHint;
  XSetWMHints(GDK_DISPLAY(), dockapp, wm_hints);
  XFree(wm_hints);
  XSetCommand(GDK_DISPLAY(), dockapp, argv, argc);

  t->gdkdockapp = gdk_window_foreign_new(dockapp);

  t->dockchild.w = gtk_plug_new(0);
  gtk_widget_add_events(t->dockchild.w, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK);
  g_signal_connect(t->dockchild.w, "button-release-event", G_CALLBACK(handle_dock_button_event), t);
  g_signal_connect(t->dockchild.w, "scroll-event", G_CALLBACK(handle_dock_scroll_event), t);
  gtk_window_set_default_size(t->dockchild.d, 64, 24);
  gtk_widget_realize(t->dockchild.w);

  gdk_window_shape_combine_mask(t->gdkdockapp, bitmap, 0, 0);
  t->label.w = gtk_label_new(NULL);
  gtk_container_add(t->dockchild.c, t->label.w);

  set_random_color(t, FALSE);
  gtk_widget_show_all(t->dockchild.w);

  gdk_window_reparent(t->dockchild.w->window, t->gdkdockapp, 0, 0);
  gdk_window_show_unraised(t->dockchild.w->window);
  /* can't use gdk for this final map, or it will clear my carefully set dockapp hints */
  XMapWindow(GDK_DISPLAY(), dockapp);

  return t;
}

static void destroy_icon(Timer t)
{
  gdk_window_destroy(t->gdkdockapp);
  gdk_window_unref(t->gdkdockapp);
  gtk_widget_destroy(t->dockchild.w);
  if (t->dialog.w) gtk_widget_destroy(t->dialog.w);
  g_slice_free(struct timer, t);
}

int main(int c, char *v[])
{
  Timer t;

  gtk_init(&c, &v);

  argc = c;
  argv = v;

  bitmap = gdk_bitmap_create_from_data(NULL, idle_bits, idle_width, idle_height);
  if (c == 3 && !parse_num(v[2])) {
    add_timer(parse_num(v[1]), v[2]);
  } else if (c > 1) while (c-- > 1)
    add_timer(parse_num(v[c]), NULL);
  else
    add_timer(0, NULL);

  gtk_main();

  return 0;
}

