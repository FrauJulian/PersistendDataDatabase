#include "person_card.h"

static char*
initials(const Person* person) {
    const char* const names[] = {
        person->first_names ? person->first_names[0] : nullptr,
        person->last_name,
    };
    const auto text = g_string_new(nullptr);
    for (gsize i = 0; i < G_N_ELEMENTS(names); i++) {
        if (names[i] && *names[i]) {
            g_string_append_unichar(text, g_unichar_toupper(g_utf8_get_char(names[i])));
        }
    }
    return g_string_free(text, FALSE);
}

static char*
card_description(const Person* person) {
    g_autofree char* name = person_full_name(person);
    if (person->id_card_number && *person->id_card_number) {
        return g_strdup_printf("%s, %s", name, person->id_card_number);
    }
    return g_steal_pointer(&name);
}

static GtkWidget*
new_initials_circle(const Person* person, const gboolean is_root) {
    g_autofree char* text = initials(person);
    const auto circle = gtk_label_new(text);
    gtk_widget_add_css_class(circle, "tree-node");
    if (is_root) {
        gtk_widget_add_css_class(circle, "tree-root");
    }
    gtk_widget_set_halign(circle, GTK_ALIGN_CENTER);
    return circle;
}

static GtkWidget*
new_name_label(const Person* person) {
    g_autofree char* name = person_full_name(person);
    const auto label = gtk_label_new(name);
    gtk_widget_add_css_class(label, "tree-name");
    gtk_label_set_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_justify(GTK_LABEL(label), GTK_JUSTIFY_CENTER);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 16);
    return label;
}

GtkWidget*
person_card_new(const Person* person, const gboolean is_root) {
    const auto content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_box_append(GTK_BOX(content), new_initials_circle(person, is_root));
    gtk_box_append(GTK_BOX(content), new_name_label(person));

    g_autofree char* description = card_description(person);
    g_autofree char* accessible_label = is_root ? g_strdup_printf("%s (ausgewählt)", description)
                                                : g_strdup(description);

    const auto button = gtk_button_new();
    gtk_widget_add_css_class(button, "flat");
    gtk_widget_add_css_class(button, "tree-button");
    gtk_button_set_child(GTK_BUTTON(button), content);
    gtk_widget_set_tooltip_text(button, description);
    gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, accessible_label, -1);
    g_object_set_data_full(G_OBJECT(button), "person-id", g_memdup2(&person->id, sizeof(gint64)), g_free);
    return button;
}
