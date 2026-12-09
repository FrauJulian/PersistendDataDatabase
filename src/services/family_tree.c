#include <math.h>
#include "../models/couple.h"
#include "../models/family.h"
#include "../models/graph.h"
#include "../models/partner_group.h"
#include "../models/partnership.h"
#include "../models/person_item.h"
#include "../models/placed_person.h"
#include "../models/tree_line.h"
#include "../models/tree_node.h"
#include "family_tree.h"

static constexpr double NODE_RADIUS = FAMILY_TREE_NODE_SIZE / 2.0;
static constexpr double GAP_BETWEEN_ROWS = FAMILY_TREE_ROW_HEIGHT - FAMILY_TREE_CELL_HEIGHT;
static constexpr double NO_ORDER_HINT = G_MAXDOUBLE;

static void
family_free(const gpointer data) {
    const auto family = (Family*)data;
    g_ptr_array_unref(family->children);
    g_free(family);
}

static void
partner_group_free(const gpointer data) {
    const auto group = (PartnerGroup*)data;
    g_ptr_array_unref(group->members);
    g_free(group);
}

static Graph
graph_new(GListModel* persons) {
    const Graph graph = {
        .persons_by_id = g_hash_table_new(g_int64_hash, g_int64_equal),
        .placed_by_id = g_hash_table_new(g_int64_hash, g_int64_equal),
        .placed = g_ptr_array_new_with_free_func(g_free),
        .couples = g_array_new(FALSE, FALSE, sizeof(Couple)),
        .families = g_ptr_array_new_with_free_func(family_free),
    };
    const auto count = g_list_model_get_n_items(persons);
    for (guint i = 0; i < count; i++) {
        const auto item = g_list_model_get_item(persons, i);
        const auto person = person_item_get_person(item);
        g_hash_table_insert(graph.persons_by_id, (gpointer)&person->id, (gpointer)person);
        g_object_unref(item);
    }
    return graph;
}

static void
graph_clear(Graph* graph) {
    g_ptr_array_unref(graph->families);
    g_ptr_array_unref(graph->placed);
    g_array_unref(graph->couples);
    g_hash_table_unref(graph->persons_by_id);
    g_hash_table_unref(graph->placed_by_id);
}

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC(Graph, graph_clear)

static PlacedPerson*
placed_person(const Graph* graph, const gint64 id) {
    if (!id) {
        return nullptr;
    }
    return g_hash_table_lookup(graph->placed_by_id, &id);
}

static PlacedPerson*
partner_in_couple(const Couple* couple, const PlacedPerson* person) {
    if (couple->first == person) {
        return couple->second;
    }
    if (couple->second == person) {
        return couple->first;
    }
    return nullptr;
}

static gboolean
same_row(const PlacedPerson* first, const PlacedPerson* second) {
    return first->generation == second->generation;
}

static double
center_x(const PlacedPerson* person) {
    return person->x + (FAMILY_TREE_CELL_WIDTH / 2.0);
}

static void
place_person(Graph* graph, const gint64 id, const int generation) {
    if (!id || g_hash_table_contains(graph->placed_by_id, &id)) {
        return;
    }
    const auto person = (Person*)g_hash_table_lookup(graph->persons_by_id, &id);
    if (!person) {
        return;
    }

    const auto placed = g_new0(PlacedPerson, 1);
    placed->person = person;
    placed->generation = generation;
    placed->order_hint = NO_ORDER_HINT;
    g_hash_table_insert(graph->placed_by_id, (gpointer)&placed->person->id, placed);
    g_ptr_array_add(graph->placed, placed);
}

static void
place_connected_persons(Graph* graph, const gint64 root_id) {
    place_person(graph, root_id, 0);
    for (guint i = 0; i < graph->placed->len; i++) {
        const PlacedPerson* const placed = g_ptr_array_index(graph->placed, i);
        const auto person = placed->person;
        const auto generation = placed->generation;

        place_person(graph, person->mother_id, generation - 1);
        place_person(graph, person->father_id, generation - 1);
        for (guint j = 0; j < person->child_ids->len; j++) {
            place_person(graph, g_array_index(person->child_ids, gint64, j), generation + 1);
        }
        for (guint j = 0; j < person->partnerships->len; j++) {
            place_person(graph, g_array_index(person->partnerships, Partnership, j).partner_id, generation);
        }
    }
}

static void
add_couple(const Graph* graph, PlacedPerson* first, PlacedPerson* second) {
    if (first == second) {
        return;
    }
    for (guint i = 0; i < graph->couples->len; i++) {
        const auto couple = &g_array_index(graph->couples, Couple, i);
        if (partner_in_couple(couple, first) == second) {
            return;
        }
    }
    const Couple couple = {first, second};
    g_array_append_val(graph->couples, couple);
}

static void
add_child_to_family(const Graph* graph, PlacedPerson* mother, PlacedPerson* father, PlacedPerson* child) {
    for (guint i = 0; i < graph->families->len; i++) {
        const auto family = (Family*)g_ptr_array_index(graph->families, i);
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

static void
add_partner_couples(const Graph* graph, PlacedPerson* placed) {
    const auto person = placed->person;
    for (guint i = 0; i < person->partnerships->len; i++) {
        const auto partner_id = g_array_index(person->partnerships, Partnership, i).partner_id;
        const auto partner = placed_person(graph, partner_id);
        if (partner) {
            add_couple(graph, placed, partner);
        }
    }
}

static PlacedPerson*
placed_parent(const Graph* graph, const PlacedPerson* child, const gint64 parent_id) {
    const auto parent = placed_person(graph, parent_id);
    return parent == child ? nullptr : parent;
}

static void
add_parents_family(const Graph* graph, PlacedPerson* placed) {
    const auto mother = placed_parent(graph, placed, placed->person->mother_id);
    const auto father = placed_parent(graph, placed, placed->person->father_id);
    if (!mother && !father) {
        return;
    }
    if (mother && father) {
        add_couple(graph, mother, father);
    }
    add_child_to_family(graph, mother, father, placed);
}

static void
collect_couples_and_families(const Graph* graph) {
    for (guint i = 0; i < graph->placed->len; i++) {
        const auto placed = (PlacedPerson*)g_ptr_array_index(graph->placed, i);
        add_partner_couples(graph, placed);
        add_parents_family(graph, placed);
    }
}

static guint
count_same_row_partners(const Graph* graph, const PlacedPerson* person) {
    auto count = 0U;
    for (guint i = 0; i < graph->couples->len; i++) {
        const auto partner = partner_in_couple(&g_array_index(graph->couples, Couple, i), person);
        if (partner && same_row(partner, person)) {
            count++;
        }
    }
    return count;
}

static void
collect_partner_chain(const Graph* graph, PlacedPerson* person, const GroupingState from_state,
                      const GroupingState to_state, GPtrArray* chain) {
    person->grouping = to_state;
    g_ptr_array_add(chain, person);
    for (guint i = 0; i < graph->couples->len; i++) {
        const auto partner = partner_in_couple(&g_array_index(graph->couples, Couple, i), person);
        if (partner && same_row(partner, person) && partner->grouping == from_state) {
            collect_partner_chain(graph, partner, from_state, to_state, chain);
        }
    }
}

static PlacedPerson*
chain_end(const Graph* graph, const GPtrArray* chain) {
    PlacedPerson* end = g_ptr_array_index(chain, 0);
    auto fewest_partners = count_same_row_partners(graph, end);
    for (guint i = 1; i < chain->len; i++) {
        PlacedPerson* const candidate = g_ptr_array_index(chain, i);
        const auto partners = count_same_row_partners(graph, candidate);
        if (partners < fewest_partners) {
            end = candidate;
            fewest_partners = partners;
        }
    }
    return end;
}

static GPtrArray*
group_partners(const Graph* graph, const GPtrArray* row) {
    const auto groups = g_ptr_array_new_with_free_func(partner_group_free);
    for (guint i = 0; i < row->len; i++) {
        const auto placed = (PlacedPerson*)g_ptr_array_index(row, i);
        if (placed->grouping != UNGROUPED) {
            continue;
        }

        const auto chain = g_ptr_array_new();
        collect_partner_chain(graph, placed, UNGROUPED, SEEN_IN_CHAIN, chain);
        const auto start = chain_end(graph, chain);
        g_ptr_array_unref(chain);

        const auto group = g_new0(PartnerGroup, 1);
        group->members = g_ptr_array_new();
        group->original_index = groups->len;
        collect_partner_chain(graph, start, SEEN_IN_CHAIN, GROUPED, group->members);
        g_ptr_array_add(groups, group);
    }
    return groups;
}

static gboolean
parents_are_above(const Family* family, const int generation) {
    if (family->mother && family->mother->generation >= generation) {
        return FALSE;
    }
    if (family->father && family->father->generation >= generation) {
        return FALSE;
    }
    return TRUE;
}

static double
parents_x(const Family* family) {
    if (family->mother && family->father) {
        return (family->mother->x + family->father->x) / 2;
    }
    return (family->mother ? family->mother : family->father)->x;
}

static void
set_order_hints_from_parents(const Graph* graph, const int generation) {
    for (guint i = 0; i < graph->families->len; i++) {
        const Family* const family = g_ptr_array_index(graph->families, i);
        if (!parents_are_above(family, generation)) {
            continue;
        }
        for (guint j = 0; j < family->children->len; j++) {
            PlacedPerson* const child = g_ptr_array_index(family->children, j);
            if (child->generation == generation) {
                child->order_hint = parents_x(family);
            }
        }
    }
}

static double
average_order_hint(const PartnerGroup* group) {
    auto sum = 0.0;
    auto count = 0U;
    for (guint i = 0; i < group->members->len; i++) {
        const PlacedPerson* const member = g_ptr_array_index(group->members, i);
        if (member->order_hint == NO_ORDER_HINT) {
            continue;
        }
        sum += member->order_hint;
        count++;
    }
    return count ? sum / count : NO_ORDER_HINT;
}

static gint
compare_groups(const gconstpointer left_group, const gconstpointer right_group) {
    const PartnerGroup* const left = *(PartnerGroup* const*)left_group;
    const PartnerGroup* const right = *(PartnerGroup* const*)right_group;
    if (left->order_hint < right->order_hint) {
        return -1;
    }
    if (left->order_hint > right->order_hint) {
        return 1;
    }
    if (left->original_index < right->original_index) {
        return -1;
    }
    return left->original_index > right->original_index;
}

static void
place_row_in_order(GPtrArray* groups) {
    for (guint i = 0; i < groups->len; i++) {
        const auto group = (PartnerGroup*)g_ptr_array_index(groups, i);
        group->order_hint = average_order_hint(group);
    }
    g_ptr_array_sort(groups, compare_groups);

    auto slot = 0;
    for (guint i = 0; i < groups->len; i++) {
        const PartnerGroup* const group = g_ptr_array_index(groups, i);
        for (guint j = 0; j < group->members->len; j++) {
            PlacedPerson* const member = g_ptr_array_index(group->members, j);
            member->x = slot++ * FAMILY_TREE_CELL_WIDTH;
        }
    }
}

static gboolean
is_parent_in_group(const Family* family, const PartnerGroup* group) {
    for (guint i = 0; i < group->members->len; i++) {
        const auto member = g_ptr_array_index(group->members, i);
        if (family->mother == member || family->father == member) {
            return TRUE;
        }
    }
    return FALSE;
}

static void
extend_range(const double value, gboolean* found, double* low, double* high) {
    if (!*found || value < *low) {
        *low = value;
    }
    if (!*found || value > *high) {
        *high = value;
    }
    *found = TRUE;
}

static gboolean
children_x_range(const Graph* graph, const PartnerGroup* group, double* low, double* high) {
    const PlacedPerson* const first = g_ptr_array_index(group->members, 0);
    auto found = FALSE;
    for (guint i = 0; i < graph->families->len; i++) {
        const Family* const family = g_ptr_array_index(graph->families, i);
        if (!is_parent_in_group(family, group)) {
            continue;
        }
        for (guint j = 0; j < family->children->len; j++) {
            const PlacedPerson* const child = g_ptr_array_index(family->children, j);
            if (child->generation <= first->generation) {
                continue;
            }
            extend_range(child->x, &found, low, high);
        }
    }
    return found;
}

static void
center_row_over_children(const Graph* graph, const GPtrArray* groups) {
    auto next_free_x = -G_MAXDOUBLE;
    for (guint i = 0; i < groups->len; i++) {
        const PartnerGroup* const group = g_ptr_array_index(groups, i);
        const PlacedPerson* const first = g_ptr_array_index(group->members, 0);
        const double group_width = (group->members->len - 1) * FAMILY_TREE_CELL_WIDTH;

        auto left = first->x;
        auto low = 0.0;
        auto high = 0.0;
        if (children_x_range(graph, group, &low, &high)) {
            left = ((low + high) / 2) - (group_width / 2);
        }
        if (left < next_free_x) {
            left = next_free_x;
        }

        for (guint j = 0; j < group->members->len; j++) {
            PlacedPerson* const member = g_ptr_array_index(group->members, j);
            member->x = left + (j * FAMILY_TREE_CELL_WIDTH);
        }
        next_free_x = left + group_width + FAMILY_TREE_CELL_WIDTH;
    }
}

static GPtrArray*
persons_in_generation(const Graph* graph, const int generation) {
    const auto row = g_ptr_array_new();
    for (guint i = 0; i < graph->placed->len; i++) {
        const auto placed = (PlacedPerson*)g_ptr_array_index(graph->placed, i);
        if (placed->generation == generation) {
            g_ptr_array_add(row, placed);
        }
    }
    return row;
}

static void
find_generation_range(Graph* graph) {
    auto min_generation = 0;
    auto max_generation = 0;
    for (guint i = 0; i < graph->placed->len; i++) {
        const PlacedPerson* const placed = g_ptr_array_index(graph->placed, i);
        if (placed->generation < min_generation) {
            min_generation = placed->generation;
        }
        if (placed->generation > max_generation) {
            max_generation = placed->generation;
        }
    }
    graph->min_generation = min_generation;
    graph->row_count = max_generation - min_generation + 1;
}

static void
arrange_rows(Graph* graph) {
    find_generation_range(graph);
    g_autoptr(GPtrArray) groups_per_row = g_ptr_array_new_full(graph->row_count, (GDestroyNotify)g_ptr_array_unref);
    for (int row = 0; row < graph->row_count; row++) {
        g_autoptr(GPtrArray) persons = persons_in_generation(graph, graph->min_generation + row);
        g_ptr_array_add(groups_per_row, group_partners(graph, persons));
    }

    for (int row = 0; row < graph->row_count; row++) {
        set_order_hints_from_parents(graph, graph->min_generation + row);
        place_row_in_order(g_ptr_array_index(groups_per_row, row));
    }

    for (int row = graph->row_count - 1; row >= 0; row--) {
        center_row_over_children(graph, g_ptr_array_index(groups_per_row, row));
    }
}

static void
add_nodes(const Graph* graph, FamilyTree* tree) {
    auto min_x = G_MAXDOUBLE;
    auto max_x = -G_MAXDOUBLE;
    for (guint i = 0; i < graph->placed->len; i++) {
        const PlacedPerson* const placed = g_ptr_array_index(graph->placed, i);
        if (placed->x < min_x) {
            min_x = placed->x;
        }
        if (placed->x > max_x) {
            max_x = placed->x;
        }
    }

    const auto shift = FAMILY_TREE_CELL_WIDTH - min_x;
    for (guint i = 0; i < graph->placed->len; i++) {
        const auto placed = (PlacedPerson*)g_ptr_array_index(graph->placed, i);
        placed->x += shift;
        placed->y = ((placed->generation - graph->min_generation) * FAMILY_TREE_ROW_HEIGHT) + FAMILY_TREE_CELL_HEIGHT;
        const TreeNode node = {placed->person->id, placed->x, placed->y, placed->generation};
        g_array_append_val(tree->nodes, node);
    }

    tree->width = max_x + shift + (2 * FAMILY_TREE_CELL_WIDTH);
    tree->height = ((graph->row_count - 1) * FAMILY_TREE_ROW_HEIGHT) + (3 * FAMILY_TREE_CELL_HEIGHT);
}

static void
add_line(const FamilyTree* tree, const double x1, const double y1, const double x2, const double y2) {
    const TreeLine line = {x1, y1, x2, y2};
    g_array_append_val(tree->lines, line);
}

static void
add_couple_line(const FamilyTree* tree, const Couple* couple) {
    const auto left = couple->first->x < couple->second->x ? couple->first : couple->second;
    const auto right = couple->first->x < couple->second->x ? couple->second : couple->first;
    add_line(tree, center_x(left) + NODE_RADIUS, left->y + NODE_RADIUS, center_x(right) - NODE_RADIUS,
             right->y + NODE_RADIUS);
}

static void
family_line_start(const Family* family, double* x, double* y) {
    if (family->mother && family->father) {
        *x = (center_x(family->mother) + center_x(family->father)) / 2;
        *y = ((family->mother->y + family->father->y) / 2) + NODE_RADIUS;
        return;
    }
    const auto parent = family->mother ? family->mother : family->father;
    *x = center_x(parent);
    *y = parent->y + FAMILY_TREE_CELL_HEIGHT;
}

static double
nearest_child_top(const Family* family, const double start_y) {
    auto nearest = ((const PlacedPerson*)g_ptr_array_index(family->children, 0))->y;
    for (guint i = 1; i < family->children->len; i++) {
        const auto top = ((const PlacedPerson*)g_ptr_array_index(family->children, i))->y;
        if (fabs(top - start_y) < fabs(nearest - start_y)) {
            nearest = top;
        }
    }
    return nearest;
}

static void
add_family_lines(const FamilyTree* tree, const Family* family) {
    double start_x;
    double start_y;
    family_line_start(family, &start_x, &start_y);
    const auto bar_y = nearest_child_top(family, start_y) - (GAP_BETWEEN_ROWS / 2.0);
    add_line(tree, start_x, start_y, start_x, bar_y);

    auto bar_left = start_x;
    auto bar_right = start_x;
    for (guint i = 0; i < family->children->len; i++) {
        const PlacedPerson* const child = g_ptr_array_index(family->children, i);
        const auto child_x = center_x(child);
        if (child_x < bar_left) {
            bar_left = child_x;
        }
        if (child_x > bar_right) {
            bar_right = child_x;
        }
        add_line(tree, child_x, bar_y, child_x, child->y);
    }
    if (bar_left < bar_right) {
        add_line(tree, bar_left, bar_y, bar_right, bar_y);
    }
}

static void
add_lines(const Graph* graph, const FamilyTree* tree) {
    for (guint i = 0; i < graph->couples->len; i++) {
        add_couple_line(tree, &g_array_index(graph->couples, Couple, i));
    }
    for (guint i = 0; i < graph->families->len; i++) {
        add_family_lines(tree, g_ptr_array_index(graph->families, i));
    }
}

static FamilyTree*
family_tree_new() {
    const auto tree = g_new0(FamilyTree, 1);
    tree->nodes = g_array_new(FALSE, FALSE, sizeof(TreeNode));
    tree->lines = g_array_new(FALSE, FALSE, sizeof(TreeLine));
    return tree;
}

FamilyTree*
family_tree_build(GListModel* persons, const gint64 root_id) {
    const auto tree = family_tree_new();
    g_auto(Graph) graph = graph_new(persons);

    place_connected_persons(&graph, root_id);
    if (graph.placed->len == 0) {
        return tree;
    }

    collect_couples_and_families(&graph);
    arrange_rows(&graph);
    add_nodes(&graph, tree);
    add_lines(&graph, tree);
    return tree;
}

void
family_tree_free(FamilyTree* tree) {
    if (!tree) {
        return;
    }
    g_array_unref(tree->nodes);
    g_array_unref(tree->lines);
    g_free(tree);
}
