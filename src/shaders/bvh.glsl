// BVH Layout
// Header
// - where are nodes (root pointer) - number of nodes?
// - where are leaves
// Nodes
// - bvh2
// - offset from this node to the children
// - can point to leaves
// Leaves
// - point to up to PRIMITIVES_PER_LEAF primitives

#define NUMBER_OF_CHILDREN                     2
#define MAX_NUMBER_OF_PRIMITIVES_PER_LEAF_NODE 6 // Leaf node means a node that contains leaves.

// Alignment should be at least 64.

struct BVHHeader
{
    uint internalNodesOffset;
    uint leavesOffset;

    // We could have some kind of meta data - like counts etc.
};

#define NODE_TYPE_INTERNAL_NODE 0
#define NODE_TYPE_TRIANGLE_LEAF 1

struct BVHNode
{
    AABB aabb;
    uint childrenOffsets[NUMBER_OF_CHILDREN];                    // -1 (so a very big number) means that it contains no children.
    uint primitiveLeaves[MAX_NUMBER_OF_PRIMITIVES_PER_LEAF_NODE] // will contan -1 (big number), when it contains no leaves.
};

// How to remove excess memory usage
// - pointer to leaf - that means, the TriangleLeaf contains up to 6 vertices.
// - reuse children offsets - 8 bits are the node type, 24 bits for offset in some blocks?
// this means, that a BVH node can point to both node and leaf. If it's a leaf, then which one - triangle instance etc...

struct TriangleLeaf
{};

// Instance Leaf etc...
