#include "person_item.h"

struct _PersonItem {
    GObject parent;
    Person* person;
};

G_DEFINE_TYPE(PersonItem, person_item, G_TYPE_OBJECT)

static void
person_item_finalize(GObject* object) {
    person_free(PERSON_ITEM(object)->person);
    G_OBJECT_CLASS(person_item_parent_class)->finalize(object);
}

static void
person_item_class_init(PersonItemClass* klass) {
    G_OBJECT_CLASS(klass)->finalize = person_item_finalize;
}

static void
person_item_init(PersonItem* self) {}

PersonItem*
person_item_new(Person* person) {
    PersonItem* const self = g_object_new(PERSON_TYPE_ITEM, nullptr);
    self->person = person;
    return self;
}

const Person*
person_item_get_person(const PersonItem* self) {
    return self->person;
}

const Person*
person_item_find(GListModel* items, const gint64 person_id) {
    const auto count = g_list_model_get_n_items(items);
    for (guint i = 0; i < count; i++) {
        g_autoptr(PersonItem) item = g_list_model_get_item(items, i);
        if (item->person->id == person_id) {
            return item->person;
        }
    }
    return nullptr;
}
