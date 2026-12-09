#pragma once

#include <gio/gio.h>

#define FAMILY_TREE_CELL_WIDTH 140
#define FAMILY_TREE_CELL_HEIGHT 150
#define FAMILY_TREE_ROW_HEIGHT 220
#define FAMILY_TREE_NODE_SIZE 96

typedef struct {
    gint64 person_id;
    double x;
    double y;
    int generation;
} TreeNode;

typedef struct {
    double x1;
    double y1;
    double x2;
    double y2;
} TreeLine;

typedef struct {
    GArray *nodes;
    GArray *lines;
    double width;
    double height;
} FamilyTree;

FamilyTree *family_tree_build(GListModel *persons, gint64 root_id);

void family_tree_free(FamilyTree *tree);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(FamilyTree, family_tree_free)
