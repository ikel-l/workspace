#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

typedef enum {
    SPICY_ICON_POWER,
    SPICY_ICON_EXIT_FULLSCREEN,
    SPICY_ICON_OPTIONS,
    SPICY_ICON_INPUT,
    SPICY_ICON_USB,
    SPICY_ICON_CLOSE,
    SPICY_ICON_INFO,
    SPICY_ICON_WARNING,
    SPICY_ICON_FULLSCREEN,
    SPICY_ICON_RESIZE,
    SPICY_ICON_VIEW,
} SpicyIcon;

void spicy_theme_load_fonts(void);

void spicy_theme_init(void);

GtkWidget *spicy_theme_button_new(SpicyIcon icon, const gchar *label, gboolean danger,
                                  gboolean opens_menu);

GtkWidget *spicy_theme_separator_new(void);

GtkWidget *spicy_theme_grip_new(void);

void spicy_theme_style_menu(GtkWidget *menu, gboolean styled);

GtkWidget *spicy_theme_usb_dialog_new(GtkWindow *parent, GtkWidget *usb_widget,
                                      const gchar *title, const gchar *close_label);

void spicy_theme_usb_dialog_update(GtkWidget *usb_widget);

typedef enum {
    SPICY_USB_ROW_IDLE,
    SPICY_USB_ROW_CONNECTING,
    SPICY_USB_ROW_CONNECTED,
    SPICY_USB_ROW_ERROR,
    SPICY_USB_ROW_UNAVAILABLE,
} SpicyUsbRowState;

#define SPICY_USB_ROW_ERROR_KEY "spicy-usb-error"

typedef SpicyUsbRowState (*SpicyUsbRowStateFunc)(GtkWidget *row, gchar **status,
                                                 gpointer user_data);

void spicy_theme_usb_dialog_set_state_func(GtkWidget *dialog, SpicyUsbRowStateFunc func,
                                           gpointer user_data);

void spicy_theme_usb_dialog_set_empty_text(GtkWidget *dialog, const gchar *title,
                                           const gchar *hint);

void spicy_theme_message_run(GtkWindow *parent, const gchar *title, const gchar *message,
                             const gchar *close_label);

GtkWidget *spicy_theme_form_dialog_new(GtkWindow *parent, SpicyIcon icon, const gchar *title,
                                       const gchar *subtitle, gint width, GtkWidget **body);

GtkWidget *spicy_theme_dialog_add_button(GtkWidget *dialog, const gchar *label, gint response,
                                         gboolean primary);

GtkWidget *spicy_theme_field_label_new(const gchar *text);

GtkWidget *spicy_theme_chip_new(const gchar *label);

void spicy_theme_style_topbar(GtkWidget *bar);

void spicy_theme_style_statusbar(GtkWidget *bar);

GtkWidget *spicy_theme_badge_new(void);

void spicy_theme_style_titlebar(GtkWindow *window);

G_END_DECLS
