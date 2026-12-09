#include "data.h"
#include "../database/database.h"
#include "../models/address_column.h"
#include "../models/address_keys.h"
#include "../models/address_param.h"
#include "../models/partnership.h"
#include "../models/person_column.h"
#include "../models/person_item.h"
#include "../models/person_param.h"
#include "../models/person_role.h"

static gboolean
is_blank(const char* text) {
    return !text || !*text;
}

static gint64
find_or_create_id(sqlite3* db, const char* label, const char* script, const char* text, const gint64 parent_id) {
    if (is_blank(text)) {
        g_warning("Missing %s", label);
        return 0;
    }
    const auto stmt = database_prepare(db, script);
    if (!stmt) {
        return 0;
    }
    database_bind_text(stmt, 1, text);
    if (parent_id) {
        sqlite3_bind_int64(stmt, 2, parent_id);
    }
    return database_run_returning_id(db, stmt);
}

static gboolean
run_with_three_ids(sqlite3* db, const char* script, const gint64 first, const gint64 second, const gint64 third) {
    const auto stmt = database_prepare(db, script);
    if (!stmt) {
        return FALSE;
    }
    sqlite3_bind_int64(stmt, 1, first);
    sqlite3_bind_int64(stmt, 2, second);
    sqlite3_bind_int64(stmt, 3, third);
    return database_run(db, stmt);
}

static Address*
address_from_row(sqlite3_stmt* stmt) {
    const auto address = address_new();
    address->id = sqlite3_column_int64(stmt, ADDRESS_COLUMN_ID);
    address->street = database_column_text(stmt, ADDRESS_COLUMN_STREET);
    address->house_number = database_column_text(stmt, ADDRESS_COLUMN_HOUSE_NUMBER);
    address->address_supplement = database_column_text(stmt, ADDRESS_COLUMN_SUPPLEMENT);
    address->postal_code = database_column_text(stmt, ADDRESS_COLUMN_POSTAL_CODE);
    address->city = database_column_text(stmt, ADDRESS_COLUMN_CITY);
    address->country_code = database_column_text(stmt, ADDRESS_COLUMN_COUNTRY_CODE);
    return address;
}

static gint64
find_or_create_city(sqlite3* db, const Address* address, const gint64 country_id) {
    if (is_blank(address->postal_code) || is_blank(address->city)) {
        g_warning("Missing postal code or city");
        return 0;
    }
    const auto stmt = database_prepare(db, "lookup/city.sql");
    if (!stmt) {
        return 0;
    }
    database_bind_text(stmt, 1, address->postal_code);
    database_bind_text(stmt, 2, address->city);
    sqlite3_bind_int64(stmt, 3, country_id);
    return database_run_returning_id(db, stmt);
}

static gboolean
find_or_create_address_keys(sqlite3* db, const Address* address, AddressKeys* keys) {
    if (is_blank(address->house_number)) {
        g_warning("Missing house number");
        return FALSE;
    }
    const auto country_id = find_or_create_id(db, "country code", "lookup/country.sql", address->country_code, 0);
    if (!country_id) {
        return FALSE;
    }

    keys->city_id = find_or_create_city(db, address, country_id);
    if (!keys->city_id) {
        return FALSE;
    }

    keys->street_id = find_or_create_id(db, "street", "lookup/street.sql", address->street, keys->city_id);
    return keys->street_id != 0;
}

static void
bind_address_fields(sqlite3_stmt* stmt, const AddressKeys* keys, const Address* address) {
    sqlite3_bind_int64(stmt, ADDRESS_PARAM_CITY_ID, keys->city_id);
    sqlite3_bind_int64(stmt, ADDRESS_PARAM_STREET_ID, keys->street_id);
    database_bind_text(stmt, ADDRESS_PARAM_HOUSE_NUMBER, address->house_number);
    database_bind_text(stmt, ADDRESS_PARAM_SUPPLEMENT, address->address_supplement ? address->address_supplement : "");
}

static gint64
insert_address(sqlite3* db, const Address* address) {
    AddressKeys keys;
    if (!find_or_create_address_keys(db, address, &keys)) {
        return 0;
    }
    const auto stmt = database_prepare(db, "address/insert.sql");
    if (!stmt) {
        return 0;
    }
    bind_address_fields(stmt, &keys, address);
    return database_run_returning_id(db, stmt);
}

static gboolean
update_address(sqlite3* db, const Address* address) {
    AddressKeys keys;
    if (!find_or_create_address_keys(db, address, &keys)) {
        return FALSE;
    }
    const auto stmt = database_prepare(db, "address/update.sql");
    if (!stmt) {
        return FALSE;
    }
    bind_address_fields(stmt, &keys, address);
    sqlite3_bind_int64(stmt, ADDRESS_PARAM_ID, address->id);
    return database_run(db, stmt) && sqlite3_changes(db) == 1;
}

static gboolean
delete_address(sqlite3* db, const gint64 id) {
    return database_run_ids(db, "address/unlink_persons.sql", id, 0)
           && database_run_ids(db, "address/delete.sql", id, 0) && sqlite3_changes(db) == 1;
}

Address*
data_get_address(sqlite3* db, const gint64 id) {
    const auto stmt = database_prepare(db, "address/select.sql");
    if (!stmt) {
        return nullptr;
    }
    sqlite3_bind_int64(stmt, 1, id);
    const auto status = sqlite3_step(stmt);
    const auto address = status == SQLITE_ROW ? address_from_row(stmt) : nullptr;
    database_finish_query(db, stmt, status == SQLITE_ROW ? SQLITE_DONE : status);
    return address;
}

gint64
data_create_address(sqlite3* db, const Address* address) {
    if (!database_begin(db)) {
        return 0;
    }
    const auto id = insert_address(db, address);
    return database_end(db, id != 0) ? id : 0;
}

gboolean
data_update_address(sqlite3* db, const Address* address) {
    if (!database_begin(db)) {
        return FALSE;
    }
    return database_end(db, update_address(db, address));
}

gboolean
data_delete_address(sqlite3* db, const gint64 id) {
    if (!database_begin(db)) {
        return FALSE;
    }
    return database_end(db, delete_address(db, id));
}

static sqlite3_stmt*
prepare_with_person_id(sqlite3* db, const char* script, const Person* person) {
    const auto stmt = database_prepare(db, script);
    if (stmt) {
        sqlite3_bind_int64(stmt, 1, person->id);
    }
    return stmt;
}

static gboolean
load_first_names(sqlite3* db, Person* person) {
    const auto stmt = prepare_with_person_id(db, "person/select_first_names.sql", person);
    if (!stmt) {
        return FALSE;
    }
    g_autoptr(GStrvBuilder) names = g_strv_builder_new();
    int status;
    while ((status = sqlite3_step(stmt)) == SQLITE_ROW) {
        g_strv_builder_add(names, (const char*)sqlite3_column_text(stmt, 0));
    }
    person->first_names = g_strv_builder_end(names);
    return database_finish_query(db, stmt, status);
}

static gboolean
load_parents(sqlite3* db, Person* person) {
    const auto stmt = prepare_with_person_id(db, "person/select_parents.sql", person);
    if (!stmt) {
        return FALSE;
    }
    int status;
    while ((status = sqlite3_step(stmt)) == SQLITE_ROW) {
        const auto role = sqlite3_column_int64(stmt, 0);
        const auto parent_id = sqlite3_column_int64(stmt, 1);
        if (role == ROLE_MOTHER) {
            person->mother_id = parent_id;
        } else {
            person->father_id = parent_id;
        }
    }
    return database_finish_query(db, stmt, status);
}

static gboolean
load_children(sqlite3* db, Person* person) {
    const auto stmt = prepare_with_person_id(db, "person/select_children.sql", person);
    if (!stmt) {
        return FALSE;
    }
    int status;
    while ((status = sqlite3_step(stmt)) == SQLITE_ROW) {
        const auto child_id = sqlite3_column_int64(stmt, 0);
        g_array_append_val(person->child_ids, child_id);
    }
    return database_finish_query(db, stmt, status);
}

static gboolean
load_partnerships(sqlite3* db, Person* person) {
    const auto stmt = prepare_with_person_id(db, "person/select_partnerships.sql", person);
    if (!stmt) {
        return FALSE;
    }
    int status;
    while ((status = sqlite3_step(stmt)) == SQLITE_ROW) {
        const Partnership partnership = {
            .partner_id = sqlite3_column_int64(stmt, 0),
            .start_date = database_column_text(stmt, 1),
            .end_date = database_column_text(stmt, 2),
        };
        g_array_append_val(person->partnerships, partnership);
    }
    return database_finish_query(db, stmt, status);
}

static gboolean
load_addresses(sqlite3* db, Person* person) {
    const auto stmt = prepare_with_person_id(db, "person/select_addresses.sql", person);
    if (!stmt) {
        return FALSE;
    }
    int status;
    while ((status = sqlite3_step(stmt)) == SQLITE_ROW) {
        g_ptr_array_add(person->addresses, address_from_row(stmt));
    }
    return database_finish_query(db, stmt, status);
}

static gboolean
load_relations(sqlite3* db, Person* person) {
    return load_first_names(db, person) && load_parents(db, person) && load_children(db, person)
           && load_partnerships(db, person) && load_addresses(db, person);
}

static void
set_main_address_index(Person* person, const gint64 main_address_id) {
    for (guint i = 0; i < person->addresses->len; i++) {
        const Address* const address = g_ptr_array_index(person->addresses, i);
        if (address->id == main_address_id) {
            person->main_address_index = i;
        }
    }
}

static Person*
person_from_row(sqlite3* db, sqlite3_stmt* stmt) {
    const auto person = person_new();
    person->id = sqlite3_column_int64(stmt, PERSON_COLUMN_ID);
    person->last_name = database_column_text(stmt, PERSON_COLUMN_LAST_NAME);
    person->social_security_number = sqlite3_column_int64(stmt, PERSON_COLUMN_SOCIAL_SECURITY_NUMBER);
    person->id_card_number = database_column_text(stmt, PERSON_COLUMN_ID_CARD_NUMBER);
    if (!load_relations(db, person)) {
        person_free(person);
        return nullptr;
    }
    set_main_address_index(person, sqlite3_column_int64(stmt, PERSON_COLUMN_MAIN_ADDRESS_ID));
    return person;
}

GListModel*
data_get_persons(sqlite3* db) {
    const auto stmt = database_prepare(db, "person/select_all.sql");
    if (!stmt) {
        return nullptr;
    }
    const auto store = g_list_store_new(PERSON_TYPE_ITEM);
    int status;
    while ((status = sqlite3_step(stmt)) == SQLITE_ROW) {
        const auto person = person_from_row(db, stmt);
        if (!person) {
            status = SQLITE_ERROR;
            break;
        }
        g_autoptr(PersonItem) item = person_item_new(person);
        g_list_store_append(store, item);
    }
    if (!database_finish_query(db, stmt, status)) {
        g_object_unref(store);
        return nullptr;
    }
    return G_LIST_MODEL(store);
}

Person*
data_get_person(sqlite3* db, const gint64 id) {
    const auto stmt = database_prepare(db, "person/select.sql");
    if (!stmt) {
        return nullptr;
    }
    sqlite3_bind_int64(stmt, 1, id);
    const auto status = sqlite3_step(stmt);
    const auto person = status == SQLITE_ROW ? person_from_row(db, stmt) : nullptr;
    database_finish_query(db, stmt, status == SQLITE_ROW ? SQLITE_DONE : status);
    return person;
}

static GArray*
save_new_addresses(sqlite3* db, const Person* person) {
    if (!person->addresses || person->main_address_index >= person->addresses->len) {
        g_warning("Missing main address");
        return nullptr;
    }
    const auto ids = g_array_sized_new(FALSE, FALSE, sizeof(gint64), person->addresses->len);
    for (guint i = 0; i < person->addresses->len; i++) {
        const Address* const address = g_ptr_array_index(person->addresses, i);
        const auto address_id = address->id ? address->id : insert_address(db, address);
        if (!address_id) {
            g_array_unref(ids);
            return nullptr;
        }
        g_array_append_val(ids, address_id);
    }
    return ids;
}

static gboolean
write_first_names(sqlite3* db, const gint64 id, const Person* person) {
    if (!person->first_names || !person->first_names[0]) {
        g_warning("Missing first name");
        return FALSE;
    }
    if (!database_run_ids(db, "person/delete_first_names.sql", id, 0)) {
        return FALSE;
    }
    for (int i = 0; person->first_names[i]; i++) {
        const auto name_id = find_or_create_id(db, "first name", "lookup/first_name.sql", person->first_names[i], 0);
        const auto position = i + 1;
        if (!name_id || !run_with_three_ids(db, "person/insert_first_name.sql", id, name_id, position)) {
            return FALSE;
        }
    }
    return TRUE;
}

static gboolean
write_parent(sqlite3* db, const gint64 id, const gint64 role, const gint64 parent_id) {
    return !parent_id || run_with_three_ids(db, "person/insert_parent.sql", id, role, parent_id);
}

static gboolean
write_parents(sqlite3* db, const gint64 id, const Person* person) {
    return database_run_ids(db, "person/delete_parents.sql", id, 0)
           && write_parent(db, id, ROLE_MOTHER, person->mother_id)
           && write_parent(db, id, ROLE_FATHER, person->father_id);
}

static gboolean
write_addresses(sqlite3* db, const gint64 id, const GArray* address_ids) {
    if (!database_run_ids(db, "person/delete_addresses.sql", id, 0)) {
        return FALSE;
    }
    for (guint i = 0; i < address_ids->len; i++) {
        if (!database_run_ids(db, "person/insert_address.sql", id, g_array_index(address_ids, gint64, i))) {
            return FALSE;
        }
    }
    return TRUE;
}

static gboolean
write_partnership(sqlite3* db, const gint64 id, const Partnership* partnership) {
    const auto stmt = database_prepare(db, "person/insert_partnership.sql");
    if (!stmt) {
        return FALSE;
    }
    sqlite3_bind_int64(stmt, 1, MIN(id, partnership->partner_id));
    sqlite3_bind_int64(stmt, 2, MAX(id, partnership->partner_id));
    database_bind_text(stmt, 3, partnership->start_date);
    database_bind_text(stmt, 4, partnership->end_date);
    return database_run(db, stmt);
}

static gboolean
write_partnerships(sqlite3* db, const gint64 id, const Person* person) {
    if (!database_run_ids(db, "person/delete_partnerships.sql", id, 0)) {
        return FALSE;
    }
    for (guint i = 0; person->partnerships && i < person->partnerships->len; i++) {
        if (!write_partnership(db, id, &g_array_index(person->partnerships, Partnership, i))) {
            return FALSE;
        }
    }
    return TRUE;
}

static gboolean
write_relations(sqlite3* db, const gint64 id, const Person* person, const GArray* address_ids) {
    return write_first_names(db, id, person) && write_parents(db, id, person) && write_addresses(db, id, address_ids)
           && write_partnerships(db, id, person);
}

static sqlite3_stmt*
prepare_person_statement(sqlite3* db, const char* script, const Person* person, const GArray* address_ids) {
    const auto last_name_id = find_or_create_id(db, "last name", "lookup/last_name.sql", person->last_name, 0);
    if (!last_name_id) {
        return nullptr;
    }
    const auto stmt = database_prepare(db, script);
    if (!stmt) {
        return nullptr;
    }
    const auto main_address_id = g_array_index(address_ids, gint64, person->main_address_index);
    sqlite3_bind_int64(stmt, PERSON_PARAM_LAST_NAME_ID, last_name_id);
    sqlite3_bind_int64(stmt, PERSON_PARAM_SOCIAL_SECURITY_NUMBER, person->social_security_number);
    database_bind_text(stmt, PERSON_PARAM_ID_CARD_NUMBER, person->id_card_number);
    sqlite3_bind_int64(stmt, PERSON_PARAM_MAIN_ADDRESS_ID, main_address_id);
    return stmt;
}

static gint64
insert_person(sqlite3* db, const Person* person) {
    g_autoptr(GArray) address_ids = save_new_addresses(db, person);
    if (!address_ids) {
        return 0;
    }
    if (!database_run(db, prepare_person_statement(db, "person/insert.sql", person, address_ids))) {
        return 0;
    }
    const gint64 id = sqlite3_last_insert_rowid(db);
    return write_relations(db, id, person, address_ids) ? id : 0;
}

static gboolean
update_person(sqlite3* db, const Person* person) {
    g_autoptr(GArray) address_ids = save_new_addresses(db, person);
    if (!address_ids) {
        return FALSE;
    }
    const auto stmt = prepare_person_statement(db, "person/update.sql", person, address_ids);
    if (!stmt) {
        return FALSE;
    }
    sqlite3_bind_int64(stmt, PERSON_PARAM_ID, person->id);
    return database_run(db, stmt) && sqlite3_changes(db) == 1 && write_relations(db, person->id, person, address_ids);
}

gint64
data_create_person(sqlite3* db, const Person* person) {
    if (!database_begin(db)) {
        return 0;
    }
    const auto id = insert_person(db, person);
    return database_end(db, id != 0) ? id : 0;
}

gboolean
data_update_person(sqlite3* db, const Person* person) {
    if (!database_begin(db)) {
        return FALSE;
    }
    return database_end(db, update_person(db, person));
}

gboolean
data_delete_person(sqlite3* db, const gint64 id) {
    return database_run_ids(db, "person/delete.sql", id, 0) && sqlite3_changes(db) == 1;
}
