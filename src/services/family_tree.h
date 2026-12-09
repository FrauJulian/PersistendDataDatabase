#pragma once

#include <gio/gio.h>
#include "../models/family_tree.h"

#define FAMILY_TREE_CELL_WIDTH  140
#define FAMILY_TREE_CELL_HEIGHT 150
#define FAMILY_TREE_ROW_HEIGHT  220
#define FAMILY_TREE_NODE_SIZE   96

FamilyTree* family_tree_build(GListModel* persons, gint64 root_id);

void family_tree_free(FamilyTree* tree);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(FamilyTree, family_tree_free)
