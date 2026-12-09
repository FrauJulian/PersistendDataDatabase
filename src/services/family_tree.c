#include <math.h>
#include "family_tree.h"
#include "../models/person_item.h"

typedef struct {
    const Person *person;
    int generation;
    double x;
    double y;
    double key;
    int mark;
} Entry;

typedef struct {
    Entry *a;
    Entry *b;
} Couple;

typedef struct {
    Entry *mother;
    Entry *father;
    GPtrArray *children;
} Family;

typedef struct {
    GPtrArray *members;
    double key;
    guint index;
} Unit;

typedef struct {
    GHashTable *persons;
    GHashTable *entries;
    GPtrArray *list;
    GArray *couples;
    GPtrArray *families;
} Graph;

static void family_free(gpointer data) {
    const auto family = (Family *) data;
    g_ptr_array_unref(family->children);
    g_free(family);
}

static void unit_free(gpointer data) {
    const auto unit = (Unit *) data;
    g_ptr_array_unref(unit->members);
    g_free(unit);
}

static Entry *entry_lookup(const Graph *graph, const gint64 id) {
    if (!id) return nullptr;
    return g_hash_table_lookup(graph->entries, &id);
}

static void visit(Graph *graph, const gint64 id, const int generation) {
    if (!id || g_hash_table_contains(graph->entries, &id)) return;
    const auto person = (Person *) g_hash_table_lookup(graph->persons, &id);
    if (!person) return;
    const auto entry = g_new0(Entry, 1);
    entry->person = person;
    entry->generation = generation;
    entry->key = G_MAXDOUBLE;
    g_hash_table_insert(graph->entries, (gpointer) &entry->person->id, entry);
    g_ptr_array_add(graph->list, entry);
}

static void collect_entries(Graph *graph, const gint64 root_id) {
    visit(graph, root_id, 0);
    for (guint i = 0; i < graph->list->len; i++) {
        const Entry *const entry = g_ptr_array_index(graph->list, i);
        const auto person = entry->person;
        const auto generation = entry->generation;
        visit(graph, person->mother_id, generation - 1);
        visit(graph, person->father_id, generation - 1);
        for (guint c = 0; c < person->child_ids->len; c++)
            visit(graph, g_array_index(person->child_ids, gint64, c), generation + 1);
        for (guint p = 0; p < person->partnerships->len; p++)
            visit(graph, g_array_index(person->partnerships, Partnership, p).partner_id, generation);
    }
}

static void add_couple(const Graph *graph, Entry *a, Entry *b) {
    if (a == b) return;
    for (guint i = 0; i < graph->couples->len; i++) {
        const auto couple = &g_array_index(graph->couples, Couple, i);
        if ((couple->a == a && couple->b == b) || (couple->a == b && couple->b == a)) return;
    }
    const Couple couple = {a, b};
    g_array_append_val(graph->couples, couple);
}

static void add_to_family(const Graph *graph, Entry *mother, Entry *father, Entry *child) {
    for (guint i = 0; i < graph->families->len; i++) {
        const auto family = (Family *) g_ptr_array_index(graph->families, i);
        if (family->mother == mother && family->father == father) {
            g_ptr_array_add(family->children, child);
            return;
        }
    }
    const auto family = g_new0(Family, 1);
    family->mother = mother;
    family->father = father;
    family->children = g_ptr_array_new();
    g_ptr_array_add(family->children, child);
    g_ptr_array_add(graph->families, family);
}

static void collect_relations(const Graph *graph) {
    for (guint i = 0; i < graph->list->len; i++) {
        const auto entry = (Entry *) g_ptr_array_index(graph->list, i);
        const auto person = entry->person;
        for (guint p = 0; p < person->partnerships->len; p++) {
            const auto partner = entry_lookup(graph, g_array_index(person->partnerships, Partnership, p).partner_id);
            if (partner) add_couple(graph, entry, partner);
        }
        auto mother = entry_lookup(graph, person->mother_id);
        auto father = entry_lookup(graph, person->father_id);
        if (mother == entry) mother = nullptr;
        if (father == entry) father = nullptr;
        if (!mother && !father) continue;
        if (mother && father) add_couple(graph, mother, father);
        add_to_family(graph, mother, father, entry);
    }
}

static guint degree(const Graph *graph, const Entry *entry) {
    guint count = 0;
    for (guint i = 0; i < graph->couples->len; i++) {
        const auto couple = &g_array_index(graph->couples, Couple, i);
        if ((couple->a == entry || couple->b == entry) && couple->a->generation == couple->b->generation) count++;
    }
    return count;
}

static void walk(const Graph *graph, Entry *entry, const int from, const int to, GPtrArray *out) {
    entry->mark = to;
    g_ptr_array_add(out, entry);
    for (guint i = 0; i < graph->couples->len; i++) {
        const auto couple = &g_array_index(graph->couples, Couple, i);
        Entry *other = nullptr;
        if (couple->a == entry) other = couple->b;
        else if (couple->b == entry) other = couple->a;
        if (other && other->generation == entry->generation && other->mark == from) walk(graph, other, from, to, out);
    }
}

static GPtrArray *build_units(const Graph *graph, const GPtrArray *row) {
    const auto units = g_ptr_array_new_with_free_func(unit_free);
    for (guint i = 0; i < row->len; i++) {
        const auto entry = (Entry *) g_ptr_array_index(row, i);
        if (entry->mark != 0) continue;
        const auto component = g_ptr_array_new();
        walk(graph, entry, 0, 1, component);
        Entry *start = g_ptr_array_index(component, 0);
        auto start_degree = degree(graph, start);
        for (guint m = 1; m < component->len; m++) {
            Entry *candidate = g_ptr_array_index(component, m);
            const auto candidate_degree = degree(graph, candidate);
            if (candidate_degree < start_degree) {
                start = candidate;
                start_degree = candidate_degree;
            }
        }
        g_ptr_array_unref(component);
        const auto unit = g_new0(Unit, 1);
        unit->members = g_ptr_array_new();
        unit->index = units->len;
        walk(graph, start, 1, 2, unit->members);
        g_ptr_array_add(units, unit);
    }
    return units;
}

static gboolean parents_above(const Family *family, const int generation) {
    if (family->mother && family->mother->generation >= generation) return FALSE;
    if (family->father && family->father->generation >= generation) return FALSE;
    return TRUE;
}

static double parent_x(const Family *family) {
    if (family->mother && family->father) return (family->mother->x + family->father->x) / 2;
    return (family->mother ? family->mother : family->father)->x;
}

static void assign_keys(const Graph *graph, const int generation) {
    for (guint i = 0; i < graph->families->len; i++) {
        const Family *const family = g_ptr_array_index(graph->families, i);
        for (guint c = 0; c < family->children->len; c++) {
            Entry *child = g_ptr_array_index(family->children, c);
            if (child->generation == generation && parents_above(family, generation)) child->key = parent_x(family);
        }
    }
}

static gint compare_units(gconstpointer a, gconstpointer b) {
    const Unit *const left = *(Unit *const *) a;
    const Unit *const right = *(Unit *const *) b;
    if (left->key < right->key) return -1;
    if (left->key > right->key) return 1;
    return left->index < right->index ? -1 : left->index > right->index;
}

static void order_row(GPtrArray *units) {
    for (guint i = 0; i < units->len; i++) {
        const auto unit = (Unit *) g_ptr_array_index(units, i);
        double sum = 0;
        guint count = 0;
        for (guint m = 0; m < unit->members->len; m++) {
            const Entry *const member = g_ptr_array_index(unit->members, m);
            if (member->key == G_MAXDOUBLE) continue;
            sum += member->key;
            count++;
        }
        unit->key = count ? sum / count : G_MAXDOUBLE;
    }
    g_ptr_array_sort(units, compare_units);
    int slot = 0;
    for (guint i = 0; i < units->len; i++) {
        const Unit *const unit = g_ptr_array_index(units, i);
        for (guint m = 0; m < unit->members->len; m++) {
            Entry *member = g_ptr_array_index(unit->members, m);
            member->x = slot++ * FAMILY_TREE_CELL_WIDTH;
        }
    }
}

static gboolean children_span(const Graph *graph, const Unit *unit, double *low, double *high) {
    const Entry *const first = g_ptr_array_index(unit->members, 0);
    const auto generation = first->generation;
    gboolean found = FALSE;
    for (guint f = 0; f < graph->families->len; f++) {
        const Family *const family = g_ptr_array_index(graph->families, f);
        gboolean mine = FALSE;
        for (guint m = 0; m < unit->members->len; m++) {
            const auto member = g_ptr_array_index(unit->members, m);
            if (family->mother == member || family->father == member) mine = TRUE;
        }
        if (!mine) continue;
        for (guint c = 0; c < family->children->len; c++) {
            const Entry *const child = g_ptr_array_index(family->children, c);
            if (child->generation <= generation) continue;
            if (!found || child->x < *low) *low = child->x;
            if (!found || child->x > *high) *high = child->x;
            found = TRUE;
        }
    }
    return found;
}

static void center_row(const Graph *graph, const GPtrArray *units) {
    double next_free = -G_MAXDOUBLE;
    for (guint i = 0; i < units->len; i++) {
        const Unit *const unit = g_ptr_array_index(units, i);
        const Entry *const first = g_ptr_array_index(unit->members, 0);
        const double span = (unit->members->len - 1) * FAMILY_TREE_CELL_WIDTH;
        double low = 0;
        double high = 0;
        double left = first->x;
        if (children_span(graph, unit, &low, &high)) left = (low + high) / 2 - span / 2;
        if (left < next_free) left = next_free;
        for (guint m = 0; m < unit->members->len; m++) {
            Entry *member = g_ptr_array_index(unit->members, m);
            member->x = left + m * FAMILY_TREE_CELL_WIDTH;
        }
        next_free = left + span + FAMILY_TREE_CELL_WIDTH;
    }
}

static void add_line(const FamilyTree *tree, const double x1, const double y1, const double x2, const double y2) {
    const TreeLine line = {x1, y1, x2, y2};
    g_array_append_val(tree->lines, line);
}

static double center_x(const Entry *entry) {
    return entry->x + FAMILY_TREE_CELL_WIDTH / 2.0;
}

static void add_couple_line(const FamilyTree *tree, const Entry *a, const Entry *b) {
    const auto left = a->x < b->x ? a : b;
    const auto right = a->x < b->x ? b : a;
    add_line(tree, center_x(left) + FAMILY_TREE_NODE_SIZE / 2.0, left->y + FAMILY_TREE_NODE_SIZE / 2.0,
             center_x(right) - FAMILY_TREE_NODE_SIZE / 2.0, right->y + FAMILY_TREE_NODE_SIZE / 2.0);
}

static void add_family_lines(const FamilyTree *tree, const Family *family) {
    double start_x;
    double start_y;
    const auto anchor = family->mother ? family->mother : family->father;
    if (family->mother && family->father) {
        start_x = (center_x(family->mother) + center_x(family->father)) / 2;
        start_y = (family->mother->y + family->father->y) / 2 + FAMILY_TREE_NODE_SIZE / 2.0;
    } else {
        start_x = center_x(anchor);
        start_y = anchor->y + FAMILY_TREE_CELL_HEIGHT;
    }
    auto child_top = ((const Entry *) g_ptr_array_index(family->children, 0))->y;
    for (guint c = 1; c < family->children->len; c++) {
        const auto top = ((const Entry *) g_ptr_array_index(family->children, c))->y;
        if (fabs(top - start_y) < fabs(child_top - start_y)) child_top = top;
    }
    const auto bar_y = child_top - (FAMILY_TREE_ROW_HEIGHT - FAMILY_TREE_CELL_HEIGHT) / 2.0;
    add_line(tree, start_x, start_y, start_x, bar_y);
    double low = start_x;
    double high = start_x;
    for (guint c = 0; c < family->children->len; c++) {
        const Entry *const child = g_ptr_array_index(family->children, c);
        const auto x = center_x(child);
        if (x < low) low = x;
        if (x > high) high = x;
        add_line(tree, x, bar_y, x, child->y);
    }
    if (low < high) add_line(tree, low, bar_y, high, bar_y);
}

FamilyTree *family_tree_build(GListModel *persons, const gint64 root_id) {
    Graph graph = {
        .persons = g_hash_table_new(g_int64_hash, g_int64_equal),
        .entries = g_hash_table_new(g_int64_hash, g_int64_equal),
        .list = g_ptr_array_new_with_free_func(g_free),
        .couples = g_array_new(FALSE, FALSE, sizeof(Couple)),
        .families = g_ptr_array_new_with_free_func(family_free),
    };
    const auto tree = g_new0(FamilyTree, 1);
    tree->nodes = g_array_new(FALSE, FALSE, sizeof(TreeNode));
    tree->lines = g_array_new(FALSE, FALSE, sizeof(TreeLine));

    const auto count = g_list_model_get_n_items(persons);
    for (guint i = 0; i < count; i++) {
        const auto item = g_list_model_get_item(persons, i);
        const auto person = person_item_get_person(item);
        g_hash_table_insert(graph.persons, (gpointer) &person->id, (gpointer) person);
        g_object_unref(item);
    }
    collect_entries(&graph, root_id);
    if (graph.list->len == 0) {
        g_ptr_array_unref(graph.list);
        g_ptr_array_unref(graph.families);
        g_array_unref(graph.couples);
        g_hash_table_unref(graph.persons);
        g_hash_table_unref(graph.entries);
        return tree;
    }
    collect_relations(&graph);

    auto min_generation = 0;
    auto max_generation = 0;
    for (guint i = 0; i < graph.list->len; i++) {
        const Entry *const entry = g_ptr_array_index(graph.list, i);
        if (entry->generation < min_generation) min_generation = entry->generation;
        if (entry->generation > max_generation) max_generation = entry->generation;
    }
    const auto rows = max_generation - min_generation + 1;
    const auto row_units = g_ptr_array_new_full(rows, (GDestroyNotify) g_ptr_array_unref);
    for (int r = 0; r < rows; r++) {
        const auto row = g_ptr_array_new();
        for (guint i = 0; i < graph.list->len; i++) {
            const auto entry = (Entry *) g_ptr_array_index(graph.list, i);
            if (entry->generation == min_generation + r) g_ptr_array_add(row, entry);
        }
        g_ptr_array_add(row_units, build_units(&graph, row));
        g_ptr_array_unref(row);
    }
    for (int r = 0; r < rows; r++) {
        assign_keys(&graph, min_generation + r);
        order_row(g_ptr_array_index(row_units, r));
    }
    for (int r = rows - 1; r >= 0; r--) center_row(&graph, g_ptr_array_index(row_units, r));

    double min_x = G_MAXDOUBLE;
    double max_x = -G_MAXDOUBLE;
    for (guint i = 0; i < graph.list->len; i++) {
        const Entry *const entry = g_ptr_array_index(graph.list, i);
        if (entry->x < min_x) min_x = entry->x;
        if (entry->x > max_x) max_x = entry->x;
    }
    const auto shift = FAMILY_TREE_CELL_WIDTH - min_x;
    for (guint i = 0; i < graph.list->len; i++) {
        const auto entry = (Entry *) g_ptr_array_index(graph.list, i);
        entry->x += shift;
        entry->y = (entry->generation - min_generation) * FAMILY_TREE_ROW_HEIGHT + FAMILY_TREE_CELL_HEIGHT;
        const TreeNode node = {entry->person->id, entry->x, entry->y, entry->generation};
        g_array_append_val(tree->nodes, node);
    }
    tree->width = max_x + shift + 2 * FAMILY_TREE_CELL_WIDTH;
    tree->height = (rows - 1) * FAMILY_TREE_ROW_HEIGHT + 2 * FAMILY_TREE_CELL_HEIGHT + FAMILY_TREE_CELL_HEIGHT;

    for (guint i = 0; i < graph.couples->len; i++) {
        const auto couple = &g_array_index(graph.couples, Couple, i);
        add_couple_line(tree, couple->a, couple->b);
    }
    for (guint i = 0; i < graph.families->len; i++) add_family_lines(tree, g_ptr_array_index(graph.families, i));

    g_ptr_array_unref(graph.families);
    g_ptr_array_unref(row_units);
    g_ptr_array_unref(graph.list);
    g_array_unref(graph.couples);
    g_hash_table_unref(graph.persons);
    g_hash_table_unref(graph.entries);
    return tree;
}

void family_tree_free(FamilyTree *tree) {
    if (!tree) return;
    g_array_unref(tree->nodes);
    g_array_unref(tree->lines);
    g_free(tree);
}
