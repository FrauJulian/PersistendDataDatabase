#include "data.h"
#include "../database/database.h"
#include "../models/person_item.h"

enum { ROLE_MOTHER = 1, ROLE_FATHER = 2 };

static gint64 lookup_id(sqlite3 *db, const char *label, const char *script, const char *text, const gint64 parent_id) {
    if (!text || !*text) {
        g_warning("Missing %s", label);
        return 0;
    }
    const auto stmt = database_prepare(db, script);
    if (!stmt) return 0;
    database_bind_text(stmt, 1, text);
    if (parent_id) sqlite3_bind_int64(stmt, 2, parent_id);
    return database_run_returning_id(db, stmt);
}


static Address *read_address(sqlite3_stmt *stmt) {
    const auto address = address_new();
    address->id = sqlite3_column_int64(stmt, 0);
    address->street = database_column_text(stmt, 1);
    address->house_number = database_column_text(stmt, 2);
    address->address_supplement = database_column_text(stmt, 3);
    address->postal_code = database_column_text(stmt, 4);
    address->city = database_column_text(stmt, 5);
    address->country_code = database_column_text(stmt, 6);
    return address;
}

typedef struct {
    gint64 city_id;
    gint64 street_id;
} AddressKeys;

static gint64 lookup_city(sqlite3 *db, const Address *address, const gint64 country_id) {
    if (!address->postal_code || !*address->postal_code || !address->city || !*address->city) {
        g_warning("Missing postal code or city");
        return 0;
    }
    const auto stmt = database_prepare(db, "lookup/city.sql");
    if (!stmt) return 0;
    database_bind_text(stmt, 1, address->postal_code);
    database_bind_text(stmt, 2, address->city);
    sqlite3_bind_int64(stmt, 3, country_id);
    return database_run_returning_id(db, stmt);
}

static gboolean resolve_address_keys(sqlite3 *db, const Address *address, AddressKeys *keys) {
    if (!address->house_number || !*address->house_number) {
        g_warning("Missing house number");
        return FALSE;
    }
    const auto country_id = lookup_id(db, "country code", "lookup/country.sql", address->country_code, 0);
    if (!country_id) return FALSE;
    keys->city_id = lookup_city(db, address, country_id);
    if (!keys->city_id) return FALSE;
    keys->street_id = lookup_id(db, "street", "lookup/street.sql", address->street, keys->city_id);
    return keys->street_id != 0;
}

static void bind_address(sqlite3_stmt *stmt, const AddressKeys *keys, const Address *address) {
    sqlite3_bind_int64(stmt, 1, keys->city_id);
    sqlite3_bind_int64(stmt, 2, keys->street_id);
    database_bind_text(stmt, 3, address->house_number);
    database_bind_text(stmt, 4, address->address_supplement ? address->address_supplement : "");
}

static gint64 insert_address(sqlite3 *db, const Address *address) {
    AddressKeys keys;
    if (!resolve_address_keys(db, address, &keys)) return 0;
    const auto stmt = database_prepare(db, "address/insert.sql");
    if (!stmt) return 0;
    bind_address(stmt, &keys, address);
    return database_run_returning_id(db, stmt);
}

Address *data_get_address(sqlite3 *db, const gint64 id) {
    const auto stmt = database_prepare(db, "address/select.sql");
    if (!stmt) return nullptr;
    sqlite3_bind_int64(stmt, 1, id);
    const auto rc = sqlite3_step(stmt);
    const auto address = rc == SQLITE_ROW ? read_address(stmt) : nullptr;
    database_finish_query(db, stmt, rc == SQLITE_ROW ? SQLITE_DONE : rc);
    return address;
}

gint64 data_create_address(sqlite3 *db, const Address *address) {
    if (!database_begin(db)) return 0;
    const auto id = insert_address(db, address);
    return database_end(db, id != 0) ? id : 0;
}

gboolean data_update_address(sqlite3 *db, const Address *address) {
    if (!database_begin(db)) return FALSE;
    AddressKeys keys;
    auto ok = resolve_address_keys(db, address, &keys);
    const auto stmt = ok ? database_prepare(db, "address/update.sql") : nullptr;
    if (stmt) {
        bind_address(stmt, &keys, address);
        sqlite3_bind_int64(stmt, 5, address->id);
    }
    ok = database_run(db, stmt) && sqlite3_changes(db) == 1;
    return database_end(db, ok);
}

gboolean data_delete_address(sqlite3 *db, const gint64 id) {
    if (!database_begin(db)) return FALSE;
    const auto ok = database_run_ids(db, "address/unlink_persons.sql", id, 0)
                        && database_run_ids(db, "address/delete.sql", id, 0)
                        && sqlite3_changes(db) == 1;
    return database_end(db, ok);
}

static sqlite3_stmt *prepare_for_person(sqlite3 *db, const char *script, const Person *person) {
    const auto stmt = database_prepare(db, script);
    if (stmt) sqlite3_bind_int64(stmt, 1, person->id);
    return stmt;
}

static gboolean load_first_names(sqlite3 *db, Person *person) {
    const auto stmt = prepare_for_person(db, "person/select_first_names.sql", person);
    if (!stmt) return FALSE;
    g_autoptr(GStrvBuilder) names = g_strv_builder_new();
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW)
        g_strv_builder_add(names, (const char *) sqlite3_column_text(stmt, 0));
    person->first_names = g_strv_builder_end(names);
    return database_finish_query(db, stmt, rc);
}

static gboolean load_parents(sqlite3 *db, Person *person) {
    const auto stmt = prepare_for_person(db, "person/select_parents.sql", person);
    if (!stmt) return FALSE;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const auto parent_id = sqlite3_column_int64(stmt, 1);
        if (sqlite3_column_int64(stmt, 0) == ROLE_MOTHER) person->mother_id = parent_id;
        else person->father_id = parent_id;
    }
    return database_finish_query(db, stmt, rc);
}

static gboolean load_children(sqlite3 *db, Person *person) {
    const auto stmt = prepare_for_person(db, "person/select_children.sql", person);
    if (!stmt) return FALSE;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const auto child_id = sqlite3_column_int64(stmt, 0);
        g_array_append_val(person->child_ids, child_id);
    }
    return database_finish_query(db, stmt, rc);
}

static gboolean load_partnerships(sqlite3 *db, Person *person) {
    const auto stmt = prepare_for_person(db, "person/select_partnerships.sql", person);
    if (!stmt) return FALSE;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const Partnership partnership = {
            .partner_id = sqlite3_column_int64(stmt, 0),
            .start_date = database_column_text(stmt, 1),
            .end_date = database_column_text(stmt, 2),
        };
        g_array_append_val(person->partnerships, partnership);
    }
    return database_finish_query(db, stmt, rc);
}

static gboolean load_addresses(sqlite3 *db, Person *person) {
    const auto stmt = prepare_for_person(db, "person/select_addresses.sql", person);
    if (!stmt) return FALSE;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW)
        g_ptr_array_add(person->addresses, read_address(stmt));
    return database_finish_query(db, stmt, rc);
}

static void set_main_address_index(Person *person, const gint64 main_address_id) {
    for (guint i = 0; i < person->addresses->len; i++) {
        if (((Address *) g_ptr_array_index(person->addresses, i))->id == main_address_id)
            person->main_address_index = i;
    }
}

static Person *read_person(sqlite3 *db, sqlite3_stmt *stmt) {
    const auto person = person_new();
    person->id = sqlite3_column_int64(stmt, 0);
    person->last_name = database_column_text(stmt, 1);
    person->social_security_number = sqlite3_column_int64(stmt, 2);
    person->id_card_number = database_column_text(stmt, 3);
    if (load_first_names(db, person) && load_parents(db, person) && load_children(db, person)
        && load_partnerships(db, person) && load_addresses(db, person)) {
        set_main_address_index(person, sqlite3_column_int64(stmt, 4));
        return person;
    }
    person_free(person);
    return nullptr;
}

GListModel *data_get_persons(sqlite3 *db) {
    const auto stmt = database_prepare(db, "person/select_all.sql");
    if (!stmt) return nullptr;
    const auto store = g_list_store_new(PERSON_TYPE_ITEM);
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const auto person = read_person(db, stmt);
        if (!person) {
            rc = SQLITE_ERROR;
            break;
        }
        g_autoptr(PersonItem) item = person_item_new(person);
        g_list_store_append(store, item);
    }
    if (!database_finish_query(db, stmt, rc)) {
        g_object_unref(store);
        return nullptr;
    }
    return G_LIST_MODEL(store);
}

Person *data_get_person(sqlite3 *db, const gint64 id) {
    const auto stmt = database_prepare(db, "person/select.sql");
    if (!stmt) return nullptr;
    sqlite3_bind_int64(stmt, 1, id);
    const auto rc = sqlite3_step(stmt);
    const auto person = rc == SQLITE_ROW ? read_person(db, stmt) : nullptr;
    database_finish_query(db, stmt, rc == SQLITE_ROW ? SQLITE_DONE : rc);
    return person;
}

static gboolean run_three_ids(sqlite3 *db, const char *script, const gint64 first, const gint64 second,
                              const gint64 third) {
    const auto stmt = database_prepare(db, script);
    if (!stmt) return FALSE;
    sqlite3_bind_int64(stmt, 1, first);
    sqlite3_bind_int64(stmt, 2, second);
    sqlite3_bind_int64(stmt, 3, third);
    return database_run(db, stmt);
}

static GArray *resolve_address_ids(sqlite3 *db, const Person *person) {
    if (!person->addresses || person->main_address_index >= person->addresses->len) {
        g_warning("Missing main address");
        return nullptr;
    }
    const auto ids = g_array_sized_new(FALSE, FALSE, sizeof(gint64), person->addresses->len);
    for (guint i = 0; i < person->addresses->len; i++) {
        const Address *const address = g_ptr_array_index(person->addresses, i);
        const auto address_id = address->id ? address->id : insert_address(db, address);
        if (!address_id) {
            g_array_unref(ids);
            return nullptr;
        }
        g_array_append_val(ids, address_id);
    }
    return ids;
}

static gboolean write_person_relations(sqlite3 *db, const gint64 id, const Person *person, const GArray *address_ids) {
    if (!person->first_names || !person->first_names[0]) {
        g_warning("Missing first name");
        return FALSE;
    }
    if (!database_run_ids(db, "person/delete_first_names.sql", id, 0)) return FALSE;
    for (int i = 0; person->first_names[i]; i++) {
        const auto name_id = lookup_id(db, "first name", "lookup/first_name.sql", person->first_names[i], 0);
        if (!name_id || !run_three_ids(db, "person/insert_first_name.sql", id, name_id, i + 1)) return FALSE;
    }

    if (!database_run_ids(db, "person/delete_parents.sql", id, 0)) return FALSE;
    const gint64 parents[][2] = {{ROLE_MOTHER, person->mother_id}, {ROLE_FATHER, person->father_id}};
    for (gsize i = 0; i < G_N_ELEMENTS(parents); i++) {
        if (parents[i][1] && !run_three_ids(db, "person/insert_parent.sql", id, parents[i][0], parents[i][1]))
            return FALSE;
    }

    if (!database_run_ids(db, "person/delete_addresses.sql", id, 0)) return FALSE;
    for (guint i = 0; i < address_ids->len; i++) {
        if (!database_run_ids(db, "person/insert_address.sql", id, g_array_index(address_ids, gint64, i)))
            return FALSE;
    }

    if (!database_run_ids(db, "person/delete_partnerships.sql", id, 0)) return FALSE;
    for (guint i = 0; person->partnerships && i < person->partnerships->len; i++) {
        const Partnership *const partnership = &g_array_index(person->partnerships, Partnership, i);
        const auto stmt = database_prepare(db, "person/insert_partnership.sql");
        if (!stmt) return FALSE;
        sqlite3_bind_int64(stmt, 1, MIN(id, partnership->partner_id));
        sqlite3_bind_int64(stmt, 2, MAX(id, partnership->partner_id));
        database_bind_text(stmt, 3, partnership->start_date);
        database_bind_text(stmt, 4, partnership->end_date);
        if (!database_run(db, stmt)) return FALSE;
    }
    return TRUE;
}

static sqlite3_stmt *prepare_person_row(sqlite3 *db, const char *script, const Person *person,
                                        const GArray *address_ids) {
    const auto last_name_id = lookup_id(db, "last name", "lookup/last_name.sql", person->last_name, 0);
    const auto stmt = last_name_id ? database_prepare(db, script) : nullptr;
    if (!stmt) return nullptr;
    sqlite3_bind_int64(stmt, 1, last_name_id);
    sqlite3_bind_int64(stmt, 2, person->social_security_number);
    database_bind_text(stmt, 3, person->id_card_number);
    sqlite3_bind_int64(stmt, 4, g_array_index(address_ids, gint64, person->main_address_index));
    return stmt;
}

gint64 data_create_person(sqlite3 *db, const Person *person) {
    if (!database_begin(db)) return 0;
    gint64 id = 0;
    g_autoptr(GArray) address_ids = resolve_address_ids(db, person);
    if (address_ids && database_run(db, prepare_person_row(db, "person/insert.sql", person, address_ids)))
        id = sqlite3_last_insert_rowid(db);
    if (id && !write_person_relations(db, id, person, address_ids)) id = 0;
    return database_end(db, id != 0) ? id : 0;
}

gboolean data_update_person(sqlite3 *db, const Person *person) {
    if (!database_begin(db)) return FALSE;
    g_autoptr(GArray) address_ids = resolve_address_ids(db, person);
    const auto stmt = address_ids ? prepare_person_row(db, "person/update.sql", person, address_ids) : nullptr;
    if (stmt) sqlite3_bind_int64(stmt, 5, person->id);
    const auto ok = database_run(db, stmt) && sqlite3_changes(db) == 1
                        && write_person_relations(db, person->id, person, address_ids);
    return database_end(db, ok);
}

gboolean data_delete_person(sqlite3 *db, const gint64 id) {
    return database_run_ids(db, "person/delete.sql", id, 0) && sqlite3_changes(db) == 1;
}
