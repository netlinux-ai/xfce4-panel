/*
 * Copyright (c) 2005-2007 Jasper Huijsmans <jasper@xfce.org>
 * Copyright (c) 2007-2010 Nick Schermer <nick@xfce.org>
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 2 of the License, or (at your option)
 * any later version.
 *
 * This library is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "pager-buttons.h"
#include "pager.h"

#include "common/panel-debug.h"
#include "common/panel-private.h"
#include "common/panel-utils.h"
#include "common/panel-xfconf.h"

#include <gtk/gtk.h>
#include <libxfce4ui/libxfce4ui.h>
#include <libxfce4windowing/libxfce4windowing.h>

#ifdef ENABLE_X11
#include <libwnck/libwnck.h>
#endif



#define WORKSPACE_SETTINGS_COMMAND "xfwm4-workspace-settings"



static void
pager_plugin_get_property (GObject *object,
                           guint prop_id,
                           GValue *value,
                           GParamSpec *pspec);
static void
pager_plugin_set_property (GObject *object,
                           guint prop_id,
                           const GValue *value,
                           GParamSpec *pspec);
static gboolean
pager_plugin_scroll_event (GtkWidget *widget,
                           GdkEventScroll *event);
#ifdef ENABLE_X11
static void
pager_plugin_hide_name (PagerPlugin *plugin);
static gboolean
pager_plugin_restore_names (gpointer data);
static void
pager_plugin_drag_begin_event (GtkWidget *widget,
                               GdkDragContext *context,
                               gpointer user_data);
static void
pager_plugin_drag_end_event (GtkWidget *widget,
                             GdkDragContext *context,
                             gpointer user_data);
#endif
static void
pager_plugin_screen_changed (GtkWidget *widget,
                             GdkScreen *previous_screen);
static void
pager_plugin_construct (XfcePanelPlugin *panel_plugin);
static void
pager_plugin_style_updated (GtkWidget *pager,
                            gpointer user_data);
static void
pager_plugin_free_data (XfcePanelPlugin *panel_plugin);
static gboolean
pager_plugin_size_changed (XfcePanelPlugin *panel_plugin,
                           gint size);
static void
pager_plugin_mode_changed (XfcePanelPlugin *panel_plugin,
                           XfcePanelPluginMode mode);
static void
pager_plugin_configure_workspace_settings (GtkWidget *button);
static void
pager_plugin_configure_plugin (XfcePanelPlugin *panel_plugin);
static gpointer
pager_plugin_get_master_plugin (PagerPlugin *plugin);
static void
pager_plugin_screen_layout_changed (PagerPlugin *plugin,
                                    gpointer screen);
static void
pager_plugin_get_preferred_width (GtkWidget *widget,
                                  gint *minimum_width,
                                  gint *natural_width);
static void
pager_plugin_get_preferred_height (GtkWidget *widget,
                                   gint *minimum_height,
                                   gint *natural_height);
static void
pager_plugin_get_preferred_width_for_height (GtkWidget *widget,
                                             gint height,
                                             gint *minimum_width,
                                             gint *natural_width);
static void
pager_plugin_get_preferred_height_for_width (GtkWidget *widget,
                                             gint width,
                                             gint *minimum_height,
                                             gint *natural_height);



struct _PagerPlugin
{
  XfcePanelPlugin __parent__;

  GtkWidget *pager;

  XfwScreen *xfw_screen;
#ifdef ENABLE_X11
#if WNCK_CHECK_VERSION(43, 0, 0)
  WnckHandle *wnck_handle;
#endif
#endif

  /* settings */
  guint scrolling : 1;
  guint wrap_workspaces : 1;
  guint miniature_view : 1;
  guint rows;
  gboolean numbering;
  gfloat ratio;

  /* additions to the miniature view, all off by default */
  guint rename_gesture;
  gboolean instant_names;
  gboolean window_dragging;
  guint unnamed_popup;
  gboolean move_workspaces;

  /* synchronize plugin with master plugin which manages workspace layout */
  guint sync_idle_id;
  gboolean sync_wait;

#ifdef ENABLE_X11
  /* renaming workspaces from the switcher */
  GtkWidget *rename_window;
  guint restore_names_id;

  /* name label shown while the pointer is over a cell */
  GtkWidget *name_window;
  GtkWidget *name_label;

  /* cell in which the left button went down */
  gint pressed_workspace;

  /* cell being Ctrl+dragged to move its workspace, or -1 */
  gint move_from;

  /* telling which clicks rename */
  guint renaming_button;
  gint last_pressed;
  gint previous_pressed;
  gint double_clicked;
  guint rename_idle_id;
#endif
};

#define NAMES_PROPERTY "/workspace-names"

/* how a workspace is renamed, in the order of the list in the properties dialog */
enum
{
  RENAME_OFF,
  RENAME_MIDDLE_CLICK,
  RENAME_DOUBLE_CLICK,
  RENAME_RIGHT_CLICK /* Ctrl+right click still opens the menu */
};

enum
{
  PROP_0,
  PROP_WORKSPACE_SCROLLING,
  PROP_WRAP_WORKSPACES,
  PROP_MINIATURE_VIEW,
  PROP_ROWS,
  PROP_NUMBERING,
  PROP_RENAME_GESTURE,
  PROP_INSTANT_NAMES,
  PROP_WINDOW_DRAGGING,
  PROP_UNNAMED_POPUP,
  PROP_MOVE_WORKSPACES
};

static GSList *plugin_list = NULL;



XFCE_PANEL_DEFINE_PLUGIN_RESIDENT (PagerPlugin, pager_plugin)



static void
pager_plugin_class_init (PagerPluginClass *klass)
{
  XfcePanelPluginClass *plugin_class;
  GObjectClass *gobject_class;
  GtkWidgetClass *widget_class;

  gobject_class = G_OBJECT_CLASS (klass);
  gobject_class->get_property = pager_plugin_get_property;
  gobject_class->set_property = pager_plugin_set_property;

  widget_class = GTK_WIDGET_CLASS (klass);
  widget_class->scroll_event = pager_plugin_scroll_event;
  widget_class->get_preferred_width = pager_plugin_get_preferred_width;
  widget_class->get_preferred_width_for_height = pager_plugin_get_preferred_width_for_height;
  widget_class->get_preferred_height = pager_plugin_get_preferred_height;
  widget_class->get_preferred_height_for_width = pager_plugin_get_preferred_height_for_width;

  plugin_class = XFCE_PANEL_PLUGIN_CLASS (klass);
  plugin_class->construct = pager_plugin_construct;
  plugin_class->free_data = pager_plugin_free_data;
  plugin_class->size_changed = pager_plugin_size_changed;
  plugin_class->mode_changed = pager_plugin_mode_changed;
  plugin_class->configure_plugin = pager_plugin_configure_plugin;

  g_object_class_install_property (gobject_class,
                                   PROP_WORKSPACE_SCROLLING,
                                   g_param_spec_boolean ("workspace-scrolling",
                                                         NULL, NULL,
                                                         TRUE,
                                                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_WRAP_WORKSPACES,
                                   g_param_spec_boolean ("wrap-workspaces",
                                                         NULL, NULL,
                                                         FALSE,
                                                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_MINIATURE_VIEW,
                                   g_param_spec_boolean ("miniature-view",
                                                         NULL, NULL,
                                                         TRUE,
                                                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_ROWS,
                                   g_param_spec_uint ("rows",
                                                      NULL, NULL,
                                                      1, 50, 1,
                                                      G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_NUMBERING,
                                   g_param_spec_boolean ("numbering",
                                                         NULL, NULL,
                                                         FALSE,
                                                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_RENAME_GESTURE,
                                   g_param_spec_uint ("rename-gesture",
                                                      NULL, NULL,
                                                      RENAME_OFF,
                                                      RENAME_RIGHT_CLICK,
                                                      RENAME_OFF,
                                                      G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_INSTANT_NAMES,
                                   g_param_spec_boolean ("instant-names",
                                                         NULL, NULL,
                                                         FALSE,
                                                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_WINDOW_DRAGGING,
                                   g_param_spec_boolean ("window-dragging",
                                                         NULL, NULL,
                                                         TRUE,
                                                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_MOVE_WORKSPACES,
                                   g_param_spec_boolean ("move-workspaces",
                                                         NULL, NULL,
                                                         FALSE,
                                                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_UNNAMED_POPUP,
                                   g_param_spec_uint ("unnamed-popup",
                                                      NULL, NULL,
                                                      UNNAMED_NAME,
                                                      UNNAMED_NOTHING,
                                                      UNNAMED_NAME,
                                                      G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));
}



static void
pager_plugin_init (PagerPlugin *plugin)
{
  PagerPlugin *master_plugin;

  plugin->xfw_screen = NULL;
  plugin->scrolling = TRUE;
  plugin->wrap_workspaces = FALSE;
  plugin->miniature_view = WINDOWING_IS_X11 ();
  plugin->numbering = FALSE;
  plugin->ratio = 1.0;
#ifdef ENABLE_X11
  plugin->last_pressed = plugin->previous_pressed = plugin->double_clicked = -1;
#endif
  plugin->rename_gesture = RENAME_OFF;
  plugin->instant_names = FALSE;
  plugin->window_dragging = TRUE;
  plugin->unnamed_popup = UNNAMED_NAME;
  plugin->move_workspaces = FALSE;
  plugin->pager = NULL;
  plugin->sync_idle_id = 0;
  plugin->sync_wait = TRUE;
#ifdef ENABLE_X11
  plugin->move_from = -1;
#if WNCK_CHECK_VERSION(43, 0, 0)
  if (WINDOWING_IS_X11 ())
    plugin->wnck_handle = wnck_handle_new (WNCK_CLIENT_TYPE_PAGER);
#endif
#endif

  master_plugin = pager_plugin_get_master_plugin (plugin);
  if (master_plugin == NULL)
    plugin->rows = 1;
  else
    plugin->rows = master_plugin->rows;

  plugin_list = g_slist_append (plugin_list, plugin);
}



static void
pager_plugin_get_property (GObject *object,
                           guint prop_id,
                           GValue *value,
                           GParamSpec *pspec)
{
  PagerPlugin *plugin = PAGER_PLUGIN (object);

  switch (prop_id)
    {
    case PROP_WORKSPACE_SCROLLING:
      g_value_set_boolean (value, plugin->scrolling);
      break;

    case PROP_WRAP_WORKSPACES:
      g_value_set_boolean (value, plugin->wrap_workspaces);
      break;

    case PROP_MINIATURE_VIEW:
      g_value_set_boolean (value, plugin->miniature_view);
      break;

    case PROP_ROWS:
      g_value_set_uint (value, plugin->rows);
      break;

    case PROP_NUMBERING:
      g_value_set_boolean (value, plugin->numbering);
      break;

    case PROP_RENAME_GESTURE:
      g_value_set_uint (value, plugin->rename_gesture);
      break;

    case PROP_INSTANT_NAMES:
      g_value_set_boolean (value, plugin->instant_names);
      break;

    case PROP_WINDOW_DRAGGING:
      g_value_set_boolean (value, plugin->window_dragging);
      break;

    case PROP_UNNAMED_POPUP:
      g_value_set_uint (value, plugin->unnamed_popup);
      break;

    case PROP_MOVE_WORKSPACES:
      g_value_set_boolean (value, plugin->move_workspaces);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
      break;
    }
}



static void
pager_plugin_set_property (GObject *object,
                           guint prop_id,
                           const GValue *value,
                           GParamSpec *pspec)
{
  PagerPlugin *plugin = PAGER_PLUGIN (object), *master_plugin;
  guint rows;

  switch (prop_id)
    {
    case PROP_WORKSPACE_SCROLLING:
      plugin->scrolling = g_value_get_boolean (value);
      break;

    case PROP_WRAP_WORKSPACES:
      plugin->wrap_workspaces = g_value_get_boolean (value);
      break;

    case PROP_MINIATURE_VIEW:
      plugin->miniature_view = g_value_get_boolean (value) && WINDOWING_IS_X11 ();
      if (plugin->xfw_screen != NULL)
        pager_plugin_screen_layout_changed (plugin, NULL);
      break;

    case PROP_ROWS:
      rows = g_value_get_uint (value);
      if (rows == plugin->rows)
        return;

      plugin->rows = rows;
      if (plugin->pager == NULL)
        return;

      master_plugin = pager_plugin_get_master_plugin (plugin);
      if (plugin == master_plugin)
        {
          /* set n_rows for master plugin and consequently workspace layout:
           * this is delayed in both cases */
#ifdef ENABLE_X11
          if (plugin->miniature_view)
            wnck_pager_set_n_rows (WNCK_PAGER (plugin->pager), plugin->rows);
          else
#endif
            pager_buttons_set_n_rows (PAGER_BUTTONS (plugin->pager), plugin->rows);

          /* set n_rows for other plugins: this will queue a pager re-creation */
          for (GSList *lp = plugin_list; lp != NULL; lp = lp->next)
            if (lp->data != plugin
                && PAGER_PLUGIN (lp->data)->xfw_screen == plugin->xfw_screen)
              g_object_set (lp->data, "rows", plugin->rows, NULL);
        }
      else
        {
          /* forward to master plugin first, else it is an internal call above */
          if (master_plugin->rows != plugin->rows)
            {
              plugin->rows = 0;
              g_object_set (master_plugin, "rows", rows, NULL);
            }
          else
            pager_plugin_screen_layout_changed (plugin, NULL);
        }
      break;

    case PROP_NUMBERING:
      plugin->numbering = g_value_get_boolean (value);

      if (plugin->pager != NULL
          && !plugin->miniature_view)
        pager_buttons_set_numbering (PAGER_BUTTONS (plugin->pager), plugin->numbering);
      break;

    case PROP_RENAME_GESTURE:
      plugin->rename_gesture = g_value_get_uint (value);
#ifdef ENABLE_X11
      if (plugin->rename_gesture == RENAME_OFF && plugin->rename_window != NULL)
        gtk_widget_destroy (plugin->rename_window);

      /* bring back saved names, giving libwnck time to learn about the workspaces */
      if (plugin->rename_gesture != RENAME_OFF && WINDOWING_IS_X11 () && plugin->restore_names_id == 0)
        plugin->restore_names_id = g_timeout_add_seconds (2, pager_plugin_restore_names, plugin);
#endif
      break;

    case PROP_INSTANT_NAMES:
      plugin->instant_names = g_value_get_boolean (value);
#ifdef ENABLE_X11
      if (plugin->pager != NULL && plugin->miniature_view)
        {
          pager_plugin_hide_name (plugin);
          gtk_widget_set_has_tooltip (plugin->pager, !plugin->instant_names);
        }
#endif
      break;

    case PROP_WINDOW_DRAGGING:
      plugin->window_dragging = g_value_get_boolean (value);
      break;

    case PROP_UNNAMED_POPUP:
      plugin->unnamed_popup = g_value_get_uint (value);

      if (plugin->pager != NULL && !plugin->miniature_view)
        pager_buttons_set_unnamed (PAGER_BUTTONS (plugin->pager), plugin->unnamed_popup);
      break;

    case PROP_MOVE_WORKSPACES:
      plugin->move_workspaces = g_value_get_boolean (value);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
      break;
    }
}



static void
pager_plugin_style_updated (GtkWidget *pager,
                            gpointer user_data)
{
  GtkWidget *toplevel = gtk_widget_get_toplevel (pager);
  GtkStyleContext *context;
  GtkCssProvider *provider;
  GdkRGBA *bg_color;
  gchar *css_string;
  gchar *color_string;

  g_return_if_fail (gtk_widget_is_toplevel (toplevel));

  /* Get the background color of the panel to draw selected and hover states */
  provider = gtk_css_provider_new ();
  context = gtk_widget_get_style_context (GTK_WIDGET (toplevel));
  gtk_style_context_get (context, GTK_STATE_FLAG_NORMAL,
                         GTK_STYLE_PROPERTY_BACKGROUND_COLOR,
                         &bg_color, NULL);
  color_string = gdk_rgba_to_string (bg_color);
  // FIXME: The shade value only works well visually for bright themes/panels
  css_string = g_strdup_printf ("wnck-pager { background: %s; }"
                                "wnck-pager:selected { background: shade(%s, 0.7); }"
                                "wnck-pager:hover { background: shade(%s, 0.9); }",
                                color_string, color_string, color_string);
  context = gtk_widget_get_style_context (pager);
  gtk_css_provider_load_from_data (provider, css_string, -1, NULL);
  gtk_style_context_add_provider (context,
                                  GTK_STYLE_PROVIDER (provider),
                                  GTK_STYLE_PROVIDER_PRIORITY_THEME);
  gdk_rgba_free (bg_color);
  g_free (color_string);
  g_free (css_string);
  g_object_unref (provider);
}



static gboolean
pager_plugin_scroll_event (GtkWidget *widget,
                           GdkEventScroll *event)
{
  PagerPlugin *plugin = PAGER_PLUGIN (widget);
  XfwWorkspace *active_ws;
  XfwWorkspace *new_ws;
  GdkMonitor *monitor;
  GList *workspaces;
  gint active_n;
  gint n_workspaces;
  GdkScrollDirection scrolling_direction;

  panel_return_val_if_fail (XFW_IS_SCREEN (plugin->xfw_screen), FALSE);

  /* leave when scrolling is not enabled */
  if (!plugin->scrolling)
    return TRUE;

  if (event->direction != GDK_SCROLL_SMOOTH)
    scrolling_direction = event->direction;
  else if (event->delta_y < 0)
    scrolling_direction = GDK_SCROLL_UP;
  else if (event->delta_y > 0)
    scrolling_direction = GDK_SCROLL_DOWN;
  else if (event->delta_x < 0)
    scrolling_direction = GDK_SCROLL_LEFT;
  else if (event->delta_x > 0)
    scrolling_direction = GDK_SCROLL_RIGHT;
  else
    {
      panel_debug_filtered (PANEL_DEBUG_PAGER, "Scrolling event with no delta happened.");
      return TRUE;
    }

  monitor = panel_utils_get_monitor_at_widget (widget);
  active_ws = panel_utils_get_active_workspace_for_monitor (plugin->xfw_screen, monitor);
  active_n = panel_utils_get_workspace_number_for_monitor (plugin->xfw_screen, monitor, active_ws);

  if (scrolling_direction == GDK_SCROLL_UP
      || scrolling_direction == GDK_SCROLL_LEFT)
    active_n--;
  else
    active_n++;

  n_workspaces = panel_utils_get_workspace_count_for_monitor (plugin->xfw_screen, monitor) - 1;

  if (plugin->wrap_workspaces)
    {
      /* wrap around */
      if (active_n < 0)
        active_n = n_workspaces;
      else if (active_n > n_workspaces)
        active_n = 0;
    }
  else if (active_n < 0 || active_n > n_workspaces)
    {
      /* we do not need to do anything */
      return TRUE;
    }

  workspaces = panel_utils_list_workspaces_for_monitor (plugin->xfw_screen, monitor);
  new_ws = g_list_nth_data (workspaces, active_n);
  g_list_free (workspaces);
  if (new_ws != NULL && active_ws != new_ws)
    xfw_workspace_activate (new_ws, NULL);

  return TRUE;
}



#ifdef ENABLE_X11
/*
 * Names given through the switcher are kept in xfconf, one entry per workspace
 * ("" for workspaces which were never renamed), because the root window
 * property does not survive the end of the X session.
 */
static XfconfChannel *
pager_plugin_names_channel (PagerPlugin *plugin)
{
  return xfconf_channel_new_with_property_base (
    XFCE_PANEL_CHANNEL_NAME, xfce_panel_plugin_get_property_base (XFCE_PANEL_PLUGIN (plugin)));
}



/* Write all names at once: wnck_workspace_change_name() builds the list from
 * cached names, so consecutive calls would overwrite each other. */
static void
pager_plugin_write_names (GPtrArray *names)
{
  GString *data = g_string_new (NULL);

  for (guint i = 0; i < names->len; i++)
    g_string_append_len (data, g_ptr_array_index (names, i),
                         strlen (g_ptr_array_index (names, i)) + 1);

  gdk_property_change (gdk_get_default_root_window (),
                       gdk_atom_intern_static_string ("_NET_DESKTOP_NAMES"),
                       gdk_atom_intern_static_string ("UTF8_STRING"),
                       8, GDK_PROP_MODE_REPLACE, (const guchar *) data->str, data->len);
  g_string_free (data, TRUE);
}



static GPtrArray *
pager_plugin_current_names (PagerPlugin *plugin)
{
  WnckScreen *screen = wnck_handle_get_default_screen (plugin->wnck_handle);
  GPtrArray *names = g_ptr_array_new_with_free_func (g_free);

  for (gint i = 0; i < wnck_screen_get_workspace_count (screen); i++)
    {
      WnckWorkspace *workspace = wnck_screen_get_workspace (screen, i);
      g_ptr_array_add (names, g_strdup (workspace != NULL ? wnck_workspace_get_name (workspace) : ""));
    }

  return names;
}



static gboolean
pager_plugin_restore_names (gpointer data)
{
  PagerPlugin *plugin = data;
  XfconfChannel *channel = pager_plugin_names_channel (plugin);
  gchar **saved = xfconf_channel_get_string_list (channel, NAMES_PROPERTY);

  if (saved != NULL && plugin->rename_gesture != RENAME_OFF)
    {
      GPtrArray *names = pager_plugin_current_names (plugin);

      for (guint i = 0; i < names->len && saved[i] != NULL; i++)
        if (*saved[i] != '\0')
          {
            g_free (g_ptr_array_index (names, i));
            g_ptr_array_index (names, i) = g_strdup (saved[i]);
          }

      if (names->len > 0)
        pager_plugin_write_names (names);

      g_ptr_array_free (names, TRUE);
    }

  g_strfreev (saved);
  g_object_unref (channel);
  plugin->restore_names_id = 0;

  return G_SOURCE_REMOVE;
}



/* Set the names of one or more workspaces; "" restores the default. All in one
 * write, see pager_plugin_write_names(). */
static void
pager_plugin_rename (PagerPlugin *plugin,
                     const gint *numbers,
                     const gchar *const *texts,
                     guint n_renamed)
{
  XfconfChannel *channel = pager_plugin_names_channel (plugin);
  GPtrArray *names = pager_plugin_current_names (plugin);
  GPtrArray *store = g_ptr_array_new_with_free_func (g_free);
  gchar **saved = xfconf_channel_get_string_list (channel, NAMES_PROPERTY);
  guint n_saved = saved != NULL ? g_strv_length (saved) : 0;

  /* the saved list keeps entries of workspaces that do not currently exist */
  for (guint i = 0; i < MAX (names->len, n_saved); i++)
    g_ptr_array_add (store, g_strdup (i < n_saved ? saved[i] : ""));

  for (guint i = 0; i < n_renamed; i++)
    {
      guint number = numbers[i];
      gchar *name;

      if (numbers[i] < 0 || number >= names->len)
        continue;

      name = g_strstrip (g_strdup (texts[i]));
      g_free (g_ptr_array_index (names, number));
      g_ptr_array_index (names, number) =
        *name != '\0' ? g_strdup (name) : g_strdup_printf (_("Workspace %d"), number + 1);
      g_free (g_ptr_array_index (store, number));
      g_ptr_array_index (store, number) = name;
    }

  pager_plugin_write_names (names);
  g_ptr_array_add (store, NULL);
  xfconf_channel_set_string_list (channel, NAMES_PROPERTY, (const gchar *const *) store->pdata);

  g_ptr_array_free (store, TRUE);
  g_ptr_array_free (names, TRUE);
  g_strfreev (saved);
  g_object_unref (channel);
}



static void
pager_plugin_rename_activate (GtkEntry *entry,
                              PagerPlugin *plugin)
{
  gint number = GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (entry), "workspace-number"));
  const gchar *text = gtk_entry_get_text (entry);

  pager_plugin_rename (plugin, &number, &text, 1);
  gtk_widget_destroy (plugin->rename_window);
}



static gboolean
pager_plugin_rename_key_press (GtkWidget *window,
                               GdkEventKey *event)
{
  if (event->keyval != GDK_KEY_Escape)
    return FALSE;

  gtk_widget_destroy (window);
  return TRUE;
}



static gboolean
pager_plugin_rename_focus_out (GtkWidget *window)
{
  gtk_widget_destroy (window);
  return FALSE;
}



static void
pager_plugin_rename_destroyed (GtkWidget *window,
                               PagerPlugin *plugin)
{
  plugin->rename_window = NULL;
  xfce_panel_plugin_block_autohide (XFCE_PANEL_PLUGIN (plugin), FALSE);
}



/* index of the workspace cell under the pointer, laid out as libwnck does */
static gint
pager_plugin_workspace_at (PagerPlugin *plugin,
                           gdouble x,
                           gdouble y)
{
  WnckScreen *screen = wnck_handle_get_default_screen (plugin->wnck_handle);
  gint n = wnck_screen_get_workspace_count (screen);
  gint rows = MAX (1, pager_plugin_get_master_plugin (plugin) != NULL
                        ? ((PagerPlugin *) pager_plugin_get_master_plugin (plugin))->rows : plugin->rows);
  gint per_row = (n + rows - 1) / rows;
  gint width = gtk_widget_get_allocated_width (plugin->pager);
  gint height = gtk_widget_get_allocated_height (plugin->pager);
  gboolean vertical = xfce_panel_plugin_get_mode (XFCE_PANEL_PLUGIN (plugin)) == XFCE_PANEL_PLUGIN_MODE_VERTICAL;
  gint n_cols = vertical ? rows : per_row;
  gint n_lines = vertical ? per_row : rows;
  gint col, line, number;

  if (n < 1)
    return -1;

  col = CLAMP ((gint) x / MAX (1, (width - (n_cols - 1)) / n_cols + 1), 0, n_cols - 1);
  line = CLAMP ((gint) y / MAX (1, (height - (n_lines - 1)) / n_lines + 1), 0, n_lines - 1);
  if (gtk_widget_get_direction (plugin->pager) == GTK_TEXT_DIR_RTL)
    col = n_cols - col - 1;

  number = vertical ? col * per_row + line : line * per_row + col;

  return number < n ? number : -1;
}



static void
pager_plugin_hide_name (PagerPlugin *plugin)
{
  if (plugin->name_window != NULL)
    gtk_widget_hide (plugin->name_window);
}



/* What the instant popup shows for a workspace, or NULL for no popup */
static gchar *
pager_plugin_popup_text (PagerPlugin *plugin,
                         WnckWorkspace *workspace)
{
  const gchar *name = wnck_workspace_get_name (workspace);
  gint number = wnck_workspace_get_number (workspace) + 1;

  if (!pager_workspace_is_unnamed (name, number))
    return g_strdup (name);

  switch (plugin->unnamed_popup)
    {
    case UNNAMED_NUMBER:
      return g_strdup_printf ("%d", number);

    case UNNAMED_NOTHING:
      return NULL;

    default:
      return name != NULL && *name != '\0' ? g_strdup (name)
                                           : g_strdup_printf (_("Workspace %d"), number);
    }
}



/* Like pager_plugin_workspace_at(), but -1 outside the switcher instead of the
 * nearest cell, so that letting go elsewhere cancels a move */
static gint
pager_plugin_cell_under (PagerPlugin *plugin,
                         gdouble x,
                         gdouble y)
{
  if (x < 0 || y < 0
      || x >= gtk_widget_get_allocated_width (plugin->pager)
      || y >= gtk_widget_get_allocated_height (plugin->pager))
    return -1;

  return pager_plugin_workspace_at (plugin, x, y);
}



/* whether a window belongs to this workspace only; those on all workspaces do not */
static gboolean
pager_plugin_window_is_on (WnckWindow *window,
                           WnckWorkspace *workspace)
{
  WnckWindowType type = wnck_window_get_window_type (window);

  return type != WNCK_WINDOW_DESKTOP && type != WNCK_WINDOW_DOCK
         && wnck_window_get_workspace (window) == workspace;
}



/* nothing to disturb: no windows and no name of its own */
static gboolean
pager_plugin_workspace_is_free (PagerPlugin *plugin,
                                WnckWorkspace *workspace)
{
  WnckScreen *screen = wnck_handle_get_default_screen (plugin->wnck_handle);

  if (!pager_workspace_is_unnamed (wnck_workspace_get_name (workspace),
                                   wnck_workspace_get_number (workspace) + 1))
    return FALSE;

  for (GList *lp = wnck_screen_get_windows_stacked (screen); lp != NULL; lp = lp->next)
    if (pager_plugin_window_is_on (lp->data, workspace))
      return FALSE;

  return TRUE;
}



/* The pointer while a workspace is being moved: a closed hand, or "not allowed"
 * over a cell that is in use. It is set by holding a grab for the drag, since a
 * window's own cursor is not reliably updated while the pointer is outside it. */
static void
pager_plugin_move_cursor (PagerPlugin *plugin,
                          const GdkEvent *event,
                          GdkWindow *window,
                          gint target)
{
  WnckScreen *screen = wnck_handle_get_default_screen (plugin->wnck_handle);
  WnckWorkspace *to = target >= 0 ? wnck_screen_get_workspace (screen, target) : NULL;
  GdkDisplay *display = gdk_window_get_display (window);
  GdkCursor *cursor;
  gboolean refused = to != NULL && target != plugin->move_from
                     && !pager_plugin_workspace_is_free (plugin, to);

  cursor = gdk_cursor_new_from_name (display, refused ? "not-allowed" : "grabbing");
  if (cursor == NULL)
    cursor = gdk_cursor_new_for_display (display, refused ? GDK_X_CURSOR : GDK_FLEUR);
  gdk_seat_grab (gdk_device_get_seat (gdk_event_get_device (event)), window,
                 GDK_SEAT_CAPABILITY_ALL_POINTING, FALSE, cursor, event, NULL, NULL);
  g_object_unref (cursor);
}



static void
pager_plugin_move_done (const GdkEvent *event)
{
  gdk_seat_ungrab (gdk_device_get_seat (gdk_event_get_device (event)));
}



/* what the label says while a workspace is being dragged over a cell */
static gchar *
pager_plugin_move_text (PagerPlugin *plugin,
                        gint target)
{
  WnckScreen *screen = wnck_handle_get_default_screen (plugin->wnck_handle);
  WnckWorkspace *from = wnck_screen_get_workspace (screen, plugin->move_from);
  WnckWorkspace *to = target >= 0 ? wnck_screen_get_workspace (screen, target) : NULL;

  if (from == NULL)
    return NULL;

  if (to == NULL || to == from)
    return g_strdup_printf (_("Moving \"%s\""), wnck_workspace_get_name (from));

  if (!pager_plugin_workspace_is_free (plugin, to))
    return g_strdup_printf (_("\"%s\" is in use"), wnck_workspace_get_name (to));

  return g_strdup_printf (_("Move \"%s\" to workspace %d"),
                          wnck_workspace_get_name (from), target + 1);
}



/* all windows of one workspace, and its name, to a free one */
static void
pager_plugin_move_workspace (PagerPlugin *plugin,
                             gint from_number,
                             gint to_number)
{
  WnckScreen *screen = wnck_handle_get_default_screen (plugin->wnck_handle);
  WnckWorkspace *from = wnck_screen_get_workspace (screen, from_number);
  WnckWorkspace *to = to_number >= 0 ? wnck_screen_get_workspace (screen, to_number) : NULL;
  const gchar *name;

  if (from == NULL || to == NULL || from == to
      || !pager_plugin_workspace_is_free (plugin, to))
    return;

  /* bottom to top: window managers raise what they move, so the order is kept */
  for (GList *lp = wnck_screen_get_windows_stacked (screen); lp != NULL; lp = lp->next)
    if (pager_plugin_window_is_on (lp->data, from))
      wnck_window_move_to_workspace (lp->data, to);

  name = wnck_workspace_get_name (from);
  if (!pager_workspace_is_unnamed (name, from_number + 1))
    {
      gchar *moved = g_strdup (name);
      const gint numbers[] = { to_number, from_number };
      const gchar *texts[] = { moved, "" };

      pager_plugin_rename (plugin, numbers, texts, 2);
      g_free (moved);
    }
}



/* Our own label instead of a GTK tooltip, which cannot be shown without delay */
static void
pager_plugin_show_name (PagerPlugin *plugin,
                        gdouble x,
                        gdouble y)
{
  gchar *text = NULL;
  WnckWorkspace *workspace = NULL;
  GdkRectangle area;
  GtkRequisition size;
  gint number, origin_x, origin_y, pos_x, pos_y, width, height;

  if (plugin->move_from >= 0)
    text = pager_plugin_move_text (plugin, pager_plugin_cell_under (plugin, x, y));
  else if (plugin->instant_names)
    {
      number = pager_plugin_workspace_at (plugin, x, y);
      if (number >= 0)
        workspace = wnck_screen_get_workspace (wnck_handle_get_default_screen (plugin->wnck_handle), number);

      if (workspace != NULL && plugin->rename_window == NULL)
        text = pager_plugin_popup_text (plugin, workspace);
    }
  else
    return;

  if (text == NULL)
    {
      pager_plugin_hide_name (plugin);
      return;
    }

  if (plugin->name_window == NULL)
    {
      plugin->name_window = gtk_window_new (GTK_WINDOW_POPUP);
      gtk_window_set_type_hint (GTK_WINDOW (plugin->name_window), GDK_WINDOW_TYPE_HINT_TOOLTIP);
      gtk_style_context_add_class (gtk_widget_get_style_context (plugin->name_window),
                                   GTK_STYLE_CLASS_TOOLTIP);
      plugin->name_label = gtk_label_new (NULL);
      g_object_set (plugin->name_label, "margin", 6, NULL);
      gtk_container_add (GTK_CONTAINER (plugin->name_window), plugin->name_label);
      gtk_widget_show (plugin->name_label);
    }

  gtk_label_set_text (GTK_LABEL (plugin->name_label), text);
  /* not visible, but lets accessibility and test tools read the popup */
  gtk_window_set_title (GTK_WINDOW (plugin->name_window), text);
  g_free (text);
  gtk_widget_get_preferred_size (plugin->name_window, NULL, &size);
  gtk_window_resize (GTK_WINDOW (plugin->name_window), size.width, size.height);

  /* next to the switcher, level with the pointer, on whichever side there is room */
  gdk_window_get_origin (gtk_widget_get_window (plugin->pager), &origin_x, &origin_y);
  width = gtk_widget_get_allocated_width (plugin->pager);
  height = gtk_widget_get_allocated_height (plugin->pager);
  gdk_monitor_get_geometry (panel_utils_get_monitor_at_widget (plugin->pager), &area);
  if (xfce_panel_plugin_get_mode (XFCE_PANEL_PLUGIN (plugin)) == XFCE_PANEL_PLUGIN_MODE_HORIZONTAL)
    {
      pos_x = CLAMP (origin_x + (gint) x - size.width / 2,
                     area.x, MAX (area.x, area.x + area.width - size.width));
      pos_y = origin_y + height + 2;
      if (pos_y + size.height > area.y + area.height)
        pos_y = origin_y - size.height - 2;
    }
  else
    {
      pos_x = origin_x + width + 2;
      if (pos_x + size.width > area.x + area.width)
        pos_x = origin_x - size.width - 2;
      pos_y = CLAMP (origin_y + (gint) y - size.height / 2,
                     area.y, MAX (area.y, area.y + area.height - size.height));
    }

  gtk_window_move (GTK_WINDOW (plugin->name_window), pos_x, pos_y);
  gtk_widget_show (plugin->name_window);
}



/* runs before libwnck's handler, which would offer to drag windows */
static gboolean
pager_plugin_query_tooltip (GtkWidget *widget,
                            gint x,
                            gint y,
                            gboolean keyboard_mode,
                            GtkTooltip *tooltip,
                            PagerPlugin *plugin)
{
  gint number = pager_plugin_workspace_at (plugin, x, y);
  WnckWorkspace *workspace;
  gchar *text;

  if (plugin->window_dragging || number < 0)
    return FALSE;

  workspace = wnck_screen_get_workspace (wnck_handle_get_default_screen (plugin->wnck_handle), number);
  if (workspace == NULL)
    return FALSE;

  text = g_strdup_printf (_("Click to switch to \"%s\""), wnck_workspace_get_name (workspace));
  gtk_tooltip_set_text (tooltip, text);
  g_free (text);

  return TRUE;
}



static gboolean
pager_plugin_motion (GtkWidget *widget,
                     GdkEventMotion *event,
                     PagerPlugin *plugin)
{
  if (plugin->move_from >= 0)
    pager_plugin_move_cursor (plugin, (const GdkEvent *) event, event->window,
                              pager_plugin_cell_under (plugin, event->x, event->y));

  pager_plugin_show_name (plugin, event->x, event->y);
  return FALSE;
}



/* also name the target while a window is dragged here from the taskbar */
static gboolean
pager_plugin_drag_motion (GtkWidget *widget,
                          GdkDragContext *context,
                          gint x,
                          gint y,
                          guint time,
                          PagerPlugin *plugin)
{
  pager_plugin_show_name (plugin, x, y);
  return FALSE;
}



static gboolean
pager_plugin_leave (GtkWidget *widget,
                    GdkEventCrossing *event,
                    PagerPlugin *plugin)
{
  pager_plugin_hide_name (plugin);
  return FALSE;
}



static void
pager_plugin_show_rename (PagerPlugin *plugin,
                          WnckWorkspace *workspace,
                          guint32 time)
{
  GtkWidget *window, *box, *label, *entry;
  gint number = wnck_workspace_get_number (workspace);
  gchar *title;
  gint x, y;

  pager_plugin_hide_name (plugin);
  if (plugin->rename_window != NULL)
    gtk_widget_destroy (plugin->rename_window);

  window = plugin->rename_window = gtk_window_new (GTK_WINDOW_TOPLEVEL);
  gtk_window_set_decorated (GTK_WINDOW (window), FALSE);
  gtk_window_set_resizable (GTK_WINDOW (window), FALSE);
  gtk_window_set_type_hint (GTK_WINDOW (window), GDK_WINDOW_TYPE_HINT_DIALOG);
  gtk_window_set_skip_taskbar_hint (GTK_WINDOW (window), TRUE);
  gtk_window_set_skip_pager_hint (GTK_WINDOW (window), TRUE);
  gtk_window_set_keep_above (GTK_WINDOW (window), TRUE);
  gtk_window_stick (GTK_WINDOW (window));

  box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
  gtk_container_set_border_width (GTK_CONTAINER (box), 6);
  gtk_container_add (GTK_CONTAINER (window), box);

  title = g_strdup_printf (_("Name of workspace %d"), number + 1);
  gtk_window_set_title (GTK_WINDOW (window), title);
  label = gtk_label_new (title);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0);
  gtk_box_pack_start (GTK_BOX (box), label, FALSE, FALSE, 0);
  g_free (title);

  entry = gtk_entry_new ();
  gtk_entry_set_width_chars (GTK_ENTRY (entry), 28);
  gtk_entry_set_text (GTK_ENTRY (entry), wnck_workspace_get_name (workspace));
  g_object_set_data (G_OBJECT (entry), "workspace-number", GINT_TO_POINTER (number));
  gtk_box_pack_start (GTK_BOX (box), entry, FALSE, FALSE, 0);

  g_signal_connect (entry, "activate", G_CALLBACK (pager_plugin_rename_activate), plugin);
  g_signal_connect (window, "key-press-event", G_CALLBACK (pager_plugin_rename_key_press), NULL);
  g_signal_connect (window, "focus-out-event", G_CALLBACK (pager_plugin_rename_focus_out), NULL);
  g_signal_connect (window, "destroy", G_CALLBACK (pager_plugin_rename_destroyed), plugin);

  xfce_panel_plugin_block_autohide (XFCE_PANEL_PLUGIN (plugin), TRUE);

  gtk_widget_show_all (box);
  gtk_widget_realize (window);
  xfce_panel_plugin_position_widget (XFCE_PANEL_PLUGIN (plugin), window, NULL, &x, &y);
  gtk_window_move (GTK_WINDOW (window), x, y);
  gtk_window_present_with_time (GTK_WINDOW (window), time);
  gtk_widget_grab_focus (entry);
}



static void
pager_plugin_rename_cell (PagerPlugin *plugin,
                          gint number,
                          guint32 time)
{
  WnckScreen *screen = wnck_handle_get_default_screen (plugin->wnck_handle);
  WnckWorkspace *workspace = number >= 0 ? wnck_screen_get_workspace (screen, number) : NULL;

  if (workspace != NULL)
    pager_plugin_show_rename (plugin, workspace, time);
}



/* after a double click, once libwnck has finished with the button release */
static gboolean
pager_plugin_rename_idle (gpointer data)
{
  PagerPlugin *plugin = data;

  plugin->rename_idle_id = 0;
  if (plugin->pager != NULL && plugin->rename_gesture == RENAME_DOUBLE_CLICK)
    pager_plugin_rename_cell (plugin, plugin->double_clicked, gtk_get_current_event_time ());

  return G_SOURCE_REMOVE;
}



/* whether this button press is the one set up to rename */
static gboolean
pager_plugin_is_rename_click (PagerPlugin *plugin,
                              GdkEventButton *event)
{
  switch (plugin->rename_gesture)
    {
    case RENAME_MIDDLE_CLICK:
      return event->button == 2;

    case RENAME_RIGHT_CLICK:
      /* with Ctrl it is left to the panel, for its menu */
      return event->button == 3 && (event->state & GDK_CONTROL_MASK) == 0;

    default:
      return FALSE;
    }
}



static gboolean
pager_plugin_button_press (GtkWidget *widget,
                           GdkEventButton *event,
                           PagerPlugin *plugin)
{
  gint number;

  pager_plugin_hide_name (plugin);
  number = pager_plugin_workspace_at (plugin, event->x, event->y);
  if (plugin->move_from >= 0)     /* its release never came */
    pager_plugin_move_done ((const GdkEvent *) event);
  plugin->move_from = -1;

  if (plugin->move_workspaces && event->button == 1
      && (event->state & GDK_CONTROL_MASK) != 0)
    {
      if (event->type == GDK_BUTTON_PRESS)
        {
          plugin->move_from = number;
          plugin->pressed_workspace = plugin->last_pressed = plugin->double_clicked = -1;
          if (number >= 0)
            pager_plugin_move_cursor (plugin, (const GdkEvent *) event, event->window, number);
        }

      /* libwnck does not get to see this drag */
      return TRUE;
    }

  if (pager_plugin_is_rename_click (plugin, event))
    {
      if (event->type == GDK_BUTTON_PRESS)
        {
          plugin->renaming_button = event->button;
          pager_plugin_rename_cell (plugin, number, event->time);
        }

      return TRUE;
    }

  if (event->button != 1)
    return FALSE;

  /* GTK counts two clicks close together as a double click even in two cells */
  if (event->type == GDK_BUTTON_PRESS)
    {
      plugin->double_clicked = -1;
      plugin->previous_pressed = plugin->last_pressed;
      plugin->last_pressed = number;
    }
  else if (event->type == GDK_2BUTTON_PRESS && plugin->rename_gesture == RENAME_DOUBLE_CLICK
           && number >= 0 && number == plugin->previous_pressed)
    plugin->double_clicked = number;

  if (plugin->window_dragging)
    return FALSE;

  /* returning TRUE keeps libwnck from seeing the left button, which
   * disables dragging windows inside the switcher */
  if (event->type == GDK_BUTTON_PRESS)
    plugin->pressed_workspace = number;

  return TRUE;
}



static gboolean
pager_plugin_button_release (GtkWidget *widget,
                             GdkEventButton *event,
                             PagerPlugin *plugin)
{
  WnckScreen *screen;
  WnckWorkspace *workspace;
  gint number;

  if (plugin->renaming_button != 0 && event->button == plugin->renaming_button)
    {
      plugin->renaming_button = 0;
      return TRUE;
    }

  if (event->button != 1)
    return FALSE;

  if (plugin->move_from >= 0)
    {
      gint from = plugin->move_from;

      plugin->move_from = -1;
      pager_plugin_move_done ((const GdkEvent *) event);
      pager_plugin_hide_name (plugin);
      pager_plugin_move_workspace (plugin, from,
                                   pager_plugin_cell_under (plugin, event->x, event->y));
      return TRUE;
    }

  number = pager_plugin_workspace_at (plugin, event->x, event->y);
  if (plugin->double_clicked >= 0)
    {
      if (number == plugin->double_clicked && plugin->rename_idle_id == 0)
        plugin->rename_idle_id = g_idle_add (pager_plugin_rename_idle, plugin);
      else if (number != plugin->double_clicked)
        plugin->double_clicked = -1;
    }

  if (plugin->window_dragging)
    return FALSE;

  if (number >= 0 && number == plugin->pressed_workspace)
    {
      screen = wnck_handle_get_default_screen (plugin->wnck_handle);
      workspace = wnck_screen_get_workspace (screen, number);
      if (workspace != NULL && workspace != wnck_screen_get_active_workspace (screen))
        wnck_workspace_activate (workspace, event->time);
    }
  plugin->pressed_workspace = -1;

  return TRUE;
}



static void
pager_plugin_drag_begin_event (GtkWidget *widget,
                               GdkDragContext *context,
                               gpointer user_data)
{
  PagerPlugin *plugin = user_data;

  panel_return_if_fail (PAGER_IS_PLUGIN (plugin));
  xfce_panel_plugin_block_autohide (XFCE_PANEL_PLUGIN (plugin), TRUE);
}



static void
pager_plugin_drag_end_event (GtkWidget *widget,
                             GdkDragContext *context,
                             gpointer user_data)
{
  PagerPlugin *plugin = user_data;

  panel_return_if_fail (PAGER_IS_PLUGIN (plugin));
  xfce_panel_plugin_block_autohide (XFCE_PANEL_PLUGIN (plugin), FALSE);
}



static void
pager_plugin_set_ratio (PagerPlugin *plugin)
{
  XfwWorkspace *workspace;
  GdkScreen *screen = gdk_screen_get_default ();
  GdkMonitor *monitor = panel_utils_get_monitor_at_widget (GTK_WIDGET (plugin));

  g_signal_handlers_disconnect_by_func (plugin->xfw_screen, pager_plugin_set_ratio, plugin);

  workspace = panel_utils_get_active_workspace_for_monitor (plugin->xfw_screen, monitor);
  if (workspace == NULL)
    {
      /* this is the right signal to get relevant information about the virtual
       * nature of active workspace, instead of "active-workspace-changed" */
      g_signal_connect_swapped (plugin->xfw_screen, "window-manager-changed",
                                G_CALLBACK (pager_plugin_set_ratio), plugin);
      return;
    }

  plugin->ratio = (gfloat) panel_screen_get_width (screen)
                  / (gfloat) panel_screen_get_height (screen);
  if (xfw_workspace_get_state (workspace) & XFW_WORKSPACE_STATE_VIRTUAL)
    {
      GdkRectangle *rect = xfw_workspace_get_geometry (workspace);
      gint scale_factor = gtk_widget_get_scale_factor (GTK_WIDGET (plugin));
      plugin->ratio *= rect->width / (panel_screen_get_width (screen) * scale_factor);
    }
}
#endif



static gpointer
pager_plugin_get_master_plugin (PagerPlugin *plugin)
{
  /* one master plugin per XfwScreen  */
  for (GSList *lp = plugin_list; lp != NULL; lp = lp->next)
    if (PAGER_PLUGIN (lp->data)->xfw_screen == plugin->xfw_screen)
      return lp->data;

  return NULL;
}



static gboolean
pager_plugin_screen_layout_changed_idle (gpointer data)
{
  PagerPlugin *plugin = data, *master_plugin;

  /* changing workspace layout in buttons-view is delayed twice: in our code
   * and in Libwnck code */
  master_plugin = pager_plugin_get_master_plugin (plugin);
  if (!master_plugin->miniature_view && plugin->sync_wait)
    {
      plugin->sync_wait = FALSE;
      return TRUE;
    }

  pager_plugin_screen_layout_changed (plugin, NULL);
  plugin->sync_wait = TRUE;
  plugin->sync_idle_id = 0;

  return FALSE;
}



static void
pager_plugin_screen_layout_changed (PagerPlugin *plugin,
                                    gpointer screen)
{
  XfcePanelPluginMode mode;
  GtkOrientation orientation;

  panel_return_if_fail (PAGER_IS_PLUGIN (plugin));
  panel_return_if_fail (XFW_IS_SCREEN (plugin->xfw_screen));

  /* changing workspace layout is delayed in Libwnck code, so we have to give time
   * to the master plugin request to be processed */
  if ((plugin != pager_plugin_get_master_plugin (plugin) || screen != NULL)
      && plugin->sync_idle_id == 0)
    {
      plugin->sync_idle_id = g_idle_add_full (
        G_PRIORITY_LOW, pager_plugin_screen_layout_changed_idle, plugin, NULL);
      return;
    }

  if (G_UNLIKELY (plugin->pager != NULL))
    gtk_widget_destroy (GTK_WIDGET (plugin->pager));

  mode = xfce_panel_plugin_get_mode (XFCE_PANEL_PLUGIN (plugin));
  orientation = (mode != XFCE_PANEL_PLUGIN_MODE_VERTICAL) ? GTK_ORIENTATION_HORIZONTAL
                                                          : GTK_ORIENTATION_VERTICAL;

#ifdef ENABLE_X11
  if (plugin->miniature_view)
    {
      pager_plugin_set_ratio (plugin);

#if WNCK_CHECK_VERSION(43, 0, 0)
      /* using a handle allows in particular the pager not to be affected by a possible
       * change of default wnck icon size in other plugins */
      plugin->pager = wnck_pager_new_with_handle (plugin->wnck_handle);
#else
      plugin->pager = wnck_pager_new ();
#endif
      g_signal_connect_after (G_OBJECT (plugin->pager), "drag-begin",
                              G_CALLBACK (pager_plugin_drag_begin_event), plugin);
      g_signal_connect_after (G_OBJECT (plugin->pager), "drag-end",
                              G_CALLBACK (pager_plugin_drag_end_event), plugin);

      /* override Libwnck scroll event handler, which does not behave as we want */
      g_signal_connect_swapped (G_OBJECT (plugin->pager), "scroll-event",
                                G_CALLBACK (pager_plugin_scroll_event), plugin);

      g_signal_connect (G_OBJECT (plugin->pager), "query-tooltip",
                        G_CALLBACK (pager_plugin_query_tooltip), plugin);
      g_signal_connect (G_OBJECT (plugin->pager), "button-press-event",
                        G_CALLBACK (pager_plugin_button_press), plugin);
      g_signal_connect (G_OBJECT (plugin->pager), "button-release-event",
                        G_CALLBACK (pager_plugin_button_release), plugin);
      g_signal_connect (G_OBJECT (plugin->pager), "motion-notify-event",
                        G_CALLBACK (pager_plugin_motion), plugin);
      g_signal_connect (G_OBJECT (plugin->pager), "leave-notify-event",
                        G_CALLBACK (pager_plugin_leave), plugin);
      g_signal_connect (G_OBJECT (plugin->pager), "drag-motion",
                        G_CALLBACK (pager_plugin_drag_motion), plugin);
      g_signal_connect_swapped (G_OBJECT (plugin->pager), "drag-leave",
                                G_CALLBACK (pager_plugin_hide_name), plugin);
      g_signal_connect_swapped (G_OBJECT (plugin->pager), "destroy",
                                G_CALLBACK (pager_plugin_hide_name), plugin);

      /* properties that change screen layout must be set after pager is anchored */
      gtk_container_add (GTK_CONTAINER (plugin), plugin->pager);
      wnck_pager_set_display_mode (WNCK_PAGER (plugin->pager), WNCK_PAGER_DISPLAY_CONTENT);
      wnck_pager_set_orientation (WNCK_PAGER (plugin->pager), orientation);
      wnck_pager_set_n_rows (WNCK_PAGER (plugin->pager), plugin->rows);
      /* set_display_mode() turned libwnck's own tooltip on */
      gtk_widget_set_has_tooltip (plugin->pager, !plugin->instant_names);
    }
  else
#endif
    {
      plugin->pager = pager_buttons_new (plugin->xfw_screen);
      pager_buttons_set_n_rows (PAGER_BUTTONS (plugin->pager), plugin->rows);
      pager_buttons_set_orientation (PAGER_BUTTONS (plugin->pager), orientation);
      pager_buttons_set_numbering (PAGER_BUTTONS (plugin->pager), plugin->numbering);
      pager_buttons_set_unnamed (PAGER_BUTTONS (plugin->pager), plugin->unnamed_popup);
      gtk_container_add (GTK_CONTAINER (plugin), plugin->pager);
    }

  gtk_widget_show (plugin->pager);

  /* Poke the style-updated signal to set the correct background color for the newly
     created widget. Otherwise it may sometimes end up transparent. */
  pager_plugin_style_updated (plugin->pager, NULL);
  g_signal_connect (G_OBJECT (plugin->pager), "style-updated",
                    G_CALLBACK (pager_plugin_style_updated), NULL);
}



static void
pager_plugin_screen_changed (GtkWidget *widget,
                             GdkScreen *previous_screen)
{
  PagerPlugin *plugin = PAGER_PLUGIN (widget);
  GdkScreen *screen;
  XfwScreen *xfw_screen;
  XfwWorkspaceManager *manager;

  xfw_screen = xfw_screen_get_default ();

  if (plugin->xfw_screen != xfw_screen)
    {
      if (plugin->xfw_screen != NULL)
        g_object_unref (plugin->xfw_screen);

      plugin->xfw_screen = xfw_screen;
      manager = xfw_screen_get_workspace_manager (xfw_screen);
      pager_plugin_screen_layout_changed (plugin, NULL);

      screen = gdk_screen_get_default ();
      g_signal_connect_object (G_OBJECT (screen), "monitors-changed",
                               G_CALLBACK (pager_plugin_screen_layout_changed), plugin, G_CONNECT_SWAPPED);
      g_signal_connect_object (G_OBJECT (screen), "size-changed",
                               G_CALLBACK (pager_plugin_screen_layout_changed), plugin, G_CONNECT_SWAPPED);
      g_signal_connect_object (G_OBJECT (xfw_screen), "window-manager-changed",
                               G_CALLBACK (pager_plugin_screen_layout_changed), plugin, G_CONNECT_SWAPPED);

      /* "viewports-changed" is only emitted on X11, where there is only one workspace group */
      g_signal_connect_object (xfw_workspace_manager_list_workspace_groups (manager)->data, "viewports-changed",
                               G_CALLBACK (pager_plugin_screen_layout_changed), plugin, G_CONNECT_SWAPPED);
    }
  else
    g_object_unref (xfw_screen);
}



/* 4.20.7-855 had a "rename-enabled" switch, which meant the middle click */
static void
pager_plugin_migrate_settings (PagerPlugin *plugin)
{
  XfconfChannel *channel = xfconf_channel_new_with_property_base (
    XFCE_PANEL_CHANNEL_NAME, xfce_panel_plugin_get_property_base (XFCE_PANEL_PLUGIN (plugin)));

  if (xfconf_channel_has_property (channel, "/rename-enabled"))
    {
      if (xfconf_channel_get_bool (channel, "/rename-enabled", FALSE)
          && !xfconf_channel_has_property (channel, "/rename-gesture"))
        xfconf_channel_set_uint (channel, "/rename-gesture", RENAME_MIDDLE_CLICK);
      xfconf_channel_reset_property (channel, "/rename-enabled", FALSE);
    }

  g_object_unref (channel);
}



static void
pager_plugin_construct (XfcePanelPlugin *panel_plugin)
{
  PagerPlugin *plugin = PAGER_PLUGIN (panel_plugin);
  GtkWidget *mi, *image;
  const PanelProperty properties[] = {
    { "workspace-scrolling", G_TYPE_BOOLEAN },
    { "wrap-workspaces", G_TYPE_BOOLEAN },
    { "miniature-view", G_TYPE_BOOLEAN },
    { "rows", G_TYPE_UINT },
    { "numbering", G_TYPE_BOOLEAN },
    { "rename-gesture", G_TYPE_UINT },
    { "instant-names", G_TYPE_BOOLEAN },
    { "window-dragging", G_TYPE_BOOLEAN },
    { "unnamed-popup", G_TYPE_UINT },
    { "move-workspaces", G_TYPE_BOOLEAN },
    { NULL }
  };

  xfce_panel_plugin_menu_show_configure (panel_plugin);

  if (WINDOWING_IS_X11 ())
    {
      mi = panel_image_menu_item_new_with_mnemonic (_("Workspace _Settings..."));
      xfce_panel_plugin_menu_insert_item (panel_plugin, GTK_MENU_ITEM (mi));
      g_signal_connect (G_OBJECT (mi), "activate",
                        G_CALLBACK (pager_plugin_configure_workspace_settings), NULL);
      gtk_widget_show (mi);

      image = gtk_image_new_from_icon_name ("org.xfce.panel.pager", GTK_ICON_SIZE_MENU);
      panel_image_menu_item_set_image (mi, image);
      gtk_widget_show (image);
    }

  pager_plugin_migrate_settings (plugin);

  panel_properties_bind (NULL, G_OBJECT (plugin),
                         xfce_panel_plugin_get_property_base (panel_plugin),
                         properties, FALSE);

  pager_plugin_screen_changed (GTK_WIDGET (plugin), NULL);
  g_signal_connect (G_OBJECT (plugin), "screen-changed",
                    G_CALLBACK (pager_plugin_screen_changed), NULL);
}



static void
pager_plugin_free_data (XfcePanelPlugin *panel_plugin)
{
  PagerPlugin *plugin = PAGER_PLUGIN (panel_plugin);

  g_signal_handlers_disconnect_by_func (G_OBJECT (plugin), pager_plugin_screen_changed, NULL);

#ifdef ENABLE_X11
  if (plugin->restore_names_id != 0)
    g_source_remove (plugin->restore_names_id);
  if (plugin->rename_idle_id != 0)
    g_source_remove (plugin->rename_idle_id);
  if (plugin->rename_window != NULL)
    gtk_widget_destroy (plugin->rename_window);
  g_clear_pointer (&plugin->name_window, gtk_widget_destroy);
#if WNCK_CHECK_VERSION(43, 0, 0)
  if (plugin->wnck_handle != NULL)
    g_object_unref (plugin->wnck_handle);
#endif
#endif

  plugin_list = g_slist_remove (plugin_list, plugin);
  if (plugin->sync_idle_id != 0)
    g_source_remove (plugin->sync_idle_id);

  g_clear_object (&plugin->xfw_screen);
}



static gboolean
pager_plugin_size_changed (XfcePanelPlugin *panel_plugin,
                           gint size)
{
  gtk_widget_queue_resize (GTK_WIDGET (panel_plugin));

  /* do not set fixed size */
  return TRUE;
}



static void
pager_plugin_mode_changed (XfcePanelPlugin *panel_plugin,
                           XfcePanelPluginMode mode)
{
  PagerPlugin *plugin = PAGER_PLUGIN (panel_plugin);
  GtkOrientation orientation;

  if (plugin->pager == NULL)
    return;

  orientation = (mode != XFCE_PANEL_PLUGIN_MODE_VERTICAL) ? GTK_ORIENTATION_HORIZONTAL
                                                          : GTK_ORIENTATION_VERTICAL;

#ifdef ENABLE_X11
  if (plugin->miniature_view)
    wnck_pager_set_orientation (WNCK_PAGER (plugin->pager), orientation);
  else
#endif
    pager_buttons_set_orientation (PAGER_BUTTONS (plugin->pager), orientation);
}



static void
pager_plugin_configure_workspace_settings (GtkWidget *button)
{
  GdkScreen *screen;
  GError *error = NULL;
  GtkWidget *toplevel;

  panel_return_if_fail (GTK_IS_WIDGET (button));

  screen = gtk_widget_get_screen (button);
  if (G_UNLIKELY (screen == NULL))
    screen = gdk_screen_get_default ();

  /* try to start the settings dialog */
  if (!xfce_spawn_command_line (screen, WORKSPACE_SETTINGS_COMMAND,
                                FALSE, FALSE, TRUE, &error))
    {
      /* show an error dialog */
      toplevel = gtk_widget_get_toplevel (button);
      xfce_dialog_show_error (GTK_WINDOW (toplevel), error,
                              _("Unable to open the workspace settings"));
      g_error_free (error);
    }
}



static void
pager_plugin_configure_n_workspaces_changed (XfwWorkspaceGroup *group,
                                             XfwWorkspace *workspace,
                                             GtkBuilder *builder)
{
  PagerPlugin *plugin;
  GdkMonitor *monitor;
  GObject *object;
  gdouble upper, value;

  panel_return_if_fail (XFW_IS_WORKSPACE_GROUP (group));
  panel_return_if_fail (GTK_IS_BUILDER (builder));

  plugin = g_object_get_data (G_OBJECT (builder), "panel-plugin");
  object = gtk_builder_get_object (builder, "rows");
  monitor = panel_utils_get_monitor_at_widget (GTK_WIDGET (plugin));
  upper = panel_utils_get_workspace_count_for_monitor (plugin->xfw_screen, monitor);
  value = MIN (gtk_adjustment_get_value (GTK_ADJUSTMENT (object)), upper);
  g_object_set (object, "upper", upper, "value", value, NULL);
}



static void
pager_plugin_configure_destroyed (gpointer data,
                                  GObject *where_the_object_was)
{
  PagerPlugin *plugin = PAGER_PLUGIN (data);
  GdkMonitor *monitor = panel_utils_get_monitor_at_widget (GTK_WIDGET (plugin));
  GList *groups = panel_utils_list_workspace_groups_for_monitor (plugin->xfw_screen, monitor);

  for (GList *lp = groups; lp != NULL; lp = lp->next)
    g_signal_handlers_disconnect_by_func (G_OBJECT (lp->data),
                                          pager_plugin_configure_n_workspaces_changed,
                                          where_the_object_was);
  g_list_free (groups);
}



/* without the instant popup the miniature view has no use for the choice */
static void
pager_plugin_configure_unnamed_usable (PagerPlugin *plugin,
                                       GParamSpec *pspec,
                                       GtkBuilder *builder)
{
  gboolean usable = !plugin->miniature_view || plugin->instant_names;

  gtk_widget_set_sensitive (GTK_WIDGET (gtk_builder_get_object (builder, "unnamed-popup")), usable);
  gtk_widget_set_sensitive (GTK_WIDGET (gtk_builder_get_object (builder, "unnamed-popup-label")), usable);
}



static void
pager_plugin_configure_plugin (XfcePanelPlugin *panel_plugin)
{
  PagerPlugin *plugin = PAGER_PLUGIN (panel_plugin);
  GtkBuilder *builder;
  GObject *dialog, *object;
  GdkMonitor *monitor;
  GList *groups;

  panel_return_if_fail (PAGER_IS_PLUGIN (plugin));

  /* setup the dialog */
  builder = panel_utils_builder_new (panel_plugin, "/org/xfce/panel/pager-dialog.glade", &dialog);
  if (G_UNLIKELY (builder == NULL))
    return;

  object = gtk_builder_get_object (builder, "settings-button");
  panel_return_if_fail (GTK_IS_BUTTON (object));
  if (WINDOWING_IS_X11 ())
    g_signal_connect (G_OBJECT (object), "clicked",
                      G_CALLBACK (pager_plugin_configure_workspace_settings), dialog);
  else
    gtk_widget_hide (GTK_WIDGET (object));

  object = gtk_builder_get_object (builder, "appearance");
  panel_return_if_fail (GTK_IS_COMBO_BOX (object));
  g_object_bind_property (G_OBJECT (plugin), "miniature-view",
                          G_OBJECT (object), "active",
                          G_BINDING_SYNC_CREATE | G_BINDING_BIDIRECTIONAL);
  gtk_widget_set_sensitive (GTK_WIDGET (object), WINDOWING_IS_X11 ());

  object = gtk_builder_get_object (builder, "rows");
  panel_return_if_fail (GTK_IS_ADJUSTMENT (object));
  g_object_bind_property (G_OBJECT (plugin), "rows",
                          G_OBJECT (object), "value",
                          G_BINDING_SYNC_CREATE | G_BINDING_BIDIRECTIONAL);

  object = gtk_builder_get_object (builder, "workspace-scrolling");
  panel_return_if_fail (GTK_IS_SWITCH (object));
  g_object_bind_property (G_OBJECT (plugin), "workspace-scrolling",
                          G_OBJECT (object), "active",
                          G_BINDING_SYNC_CREATE | G_BINDING_BIDIRECTIONAL);

  object = gtk_builder_get_object (builder, "wrap-workspaces");
  panel_return_if_fail (GTK_IS_SWITCH (object));
  g_object_bind_property (G_OBJECT (plugin), "wrap-workspaces",
                          G_OBJECT (object), "active",
                          G_BINDING_SYNC_CREATE | G_BINDING_BIDIRECTIONAL);

  object = gtk_builder_get_object (builder, "numbering-label");
  g_object_bind_property (G_OBJECT (plugin), "miniature-view",
                          G_OBJECT (object), "visible",
                          G_BINDING_SYNC_CREATE | G_BINDING_DEFAULT | G_BINDING_INVERT_BOOLEAN);
  object = gtk_builder_get_object (builder, "numbering");
  panel_return_if_fail (GTK_IS_SWITCH (object));
  g_object_bind_property (G_OBJECT (plugin), "miniature-view",
                          G_OBJECT (object), "visible",
                          G_BINDING_SYNC_CREATE | G_BINDING_DEFAULT | G_BINDING_INVERT_BOOLEAN);
  g_object_bind_property (G_OBJECT (plugin), "numbering",
                          G_OBJECT (object), "active",
                          G_BINDING_SYNC_CREATE | G_BINDING_BIDIRECTIONAL);

  /* the additions only work on the miniature view */
  {
    const gchar *switches[] = { "rename-gesture", "instant-names", "window-dragging",
                                "move-workspaces" };

    for (guint i = 0; i < G_N_ELEMENTS (switches); i++)
      {
        gchar *label_id = g_strconcat (switches[i], "-label", NULL);
        GObject *label = gtk_builder_get_object (builder, label_id);

        object = gtk_builder_get_object (builder, switches[i]);
        panel_return_if_fail (GTK_IS_WIDGET (object) && GTK_IS_WIDGET (label));
        g_object_bind_property (G_OBJECT (plugin), "miniature-view", label, "visible",
                                G_BINDING_SYNC_CREATE);
        g_object_bind_property (G_OBJECT (plugin), "miniature-view", object, "visible",
                                G_BINDING_SYNC_CREATE);
        g_object_bind_property (G_OBJECT (plugin), switches[i], object, "active",
                                G_BINDING_SYNC_CREATE | G_BINDING_BIDIRECTIONAL);
        g_free (label_id);
      }
  }

  object = gtk_builder_get_object (builder, "unnamed-popup");
  panel_return_if_fail (GTK_IS_COMBO_BOX (object));
  g_object_bind_property (G_OBJECT (plugin), "unnamed-popup", object, "active",
                          G_BINDING_SYNC_CREATE | G_BINDING_BIDIRECTIONAL);
  g_signal_connect_object (plugin, "notify::miniature-view",
                           G_CALLBACK (pager_plugin_configure_unnamed_usable), builder, 0);
  g_signal_connect_object (plugin, "notify::instant-names",
                           G_CALLBACK (pager_plugin_configure_unnamed_usable), builder, 0);
  pager_plugin_configure_unnamed_usable (plugin, NULL, builder);

  /* signals to monitor number of workspace changes */
  g_object_set_data (G_OBJECT (builder), "panel-plugin", panel_plugin);
  g_object_weak_ref (G_OBJECT (builder), pager_plugin_configure_destroyed, plugin);
  monitor = panel_utils_get_monitor_at_widget (GTK_WIDGET (panel_plugin));
  groups = panel_utils_list_workspace_groups_for_monitor (plugin->xfw_screen, monitor);
  for (GList *lp = groups; lp != NULL; lp = lp->next)
    {
      g_signal_connect (G_OBJECT (lp->data), "workspace-added",
                        G_CALLBACK (pager_plugin_configure_n_workspaces_changed), builder);
      g_signal_connect (G_OBJECT (lp->data), "workspace-removed",
                        G_CALLBACK (pager_plugin_configure_n_workspaces_changed), builder);
      pager_plugin_configure_n_workspaces_changed (lp->data, NULL, builder);
    }
  g_list_free (groups);

  gtk_widget_show (GTK_WIDGET (dialog));
}


static void
pager_plugin_get_preferred_width (GtkWidget *widget,
                                  gint *minimum_width,
                                  gint *natural_width)
{
  PagerPlugin *plugin = PAGER_PLUGIN (widget);
  XfcePanelPluginMode mode;
  gint n_workspaces, n_cols;
  gint min_width = 0;
  gint nat_width = 0;

  if (plugin->pager != NULL)
    gtk_widget_get_preferred_width (plugin->pager, &min_width, &nat_width);

  mode = xfce_panel_plugin_get_mode (XFCE_PANEL_PLUGIN (plugin));
  if (mode == XFCE_PANEL_PLUGIN_MODE_VERTICAL || mode == XFCE_PANEL_PLUGIN_MODE_DESKBAR)
    min_width = nat_width = xfce_panel_plugin_get_size (XFCE_PANEL_PLUGIN (plugin));
  else if (plugin->miniature_view)
    {
      GdkMonitor *monitor = panel_utils_get_monitor_at_widget (widget);
      n_workspaces = panel_utils_get_workspace_count_for_monitor (plugin->xfw_screen, monitor);
      n_cols = MAX (1, (n_workspaces + plugin->rows - 1) / plugin->rows);
      min_width = nat_width = (gint) (xfce_panel_plugin_get_size (XFCE_PANEL_PLUGIN (plugin)) / plugin->rows * plugin->ratio * n_cols);
    }

  if (minimum_width != NULL)
    *minimum_width = min_width;

  if (natural_width != NULL)
    *natural_width = nat_width;
}

static void
pager_plugin_get_preferred_height (GtkWidget *widget,
                                   gint *minimum_height,
                                   gint *natural_height)
{
  PagerPlugin *plugin = PAGER_PLUGIN (widget);
  XfcePanelPluginMode mode;
  gint n_workspaces, n_cols;
  gint min_height = 0;
  gint nat_height = 0;

  if (plugin->pager != NULL)
    gtk_widget_get_preferred_height (plugin->pager, &min_height, &nat_height);

  mode = xfce_panel_plugin_get_mode (XFCE_PANEL_PLUGIN (plugin));
  if (mode == XFCE_PANEL_PLUGIN_MODE_HORIZONTAL)
    min_height = nat_height = xfce_panel_plugin_get_size (XFCE_PANEL_PLUGIN (plugin));
  else if (plugin->miniature_view)
    {
      GdkMonitor *monitor = panel_utils_get_monitor_at_widget (widget);
      n_workspaces = panel_utils_get_workspace_count_for_monitor (plugin->xfw_screen, monitor);
      n_cols = MAX (1, (n_workspaces + plugin->rows - 1) / plugin->rows);
      if (mode == XFCE_PANEL_PLUGIN_MODE_VERTICAL)
        min_height = nat_height = (gint) (xfce_panel_plugin_get_size (XFCE_PANEL_PLUGIN (plugin)) / plugin->rows / plugin->ratio * n_cols);
      else /* (mode == XFCE_PANEL_PLUGIN_MODE_DESKBAR) */
        min_height = nat_height = (gint) (xfce_panel_plugin_get_size (XFCE_PANEL_PLUGIN (plugin)) / n_cols / plugin->ratio * plugin->rows);
    }

  if (minimum_height != NULL)
    *minimum_height = min_height;

  if (natural_height != NULL)
    *natural_height = nat_height;
}

static void
pager_plugin_get_preferred_width_for_height (GtkWidget *widget,
                                             gint height,
                                             gint *minimum_width,
                                             gint *natural_width)
{
  pager_plugin_get_preferred_width (widget, minimum_width, natural_width);
}

static void
pager_plugin_get_preferred_height_for_width (GtkWidget *widget,
                                             gint width,
                                             gint *minimum_height,
                                             gint *natural_height)
{
  pager_plugin_get_preferred_height (widget, minimum_height, natural_height);
}
