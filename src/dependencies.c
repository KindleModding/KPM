#include "dependencies.h"

#include "kpm/kpkg.h"
#include "kpm/kpm.h"
#include "kpm/kpmio.h"
#include "kpm/semver.h"
#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "internal_utils.h"
#include "array.h"

bool NodeIdxEq(NodeIdx a, NodeIdx b) { return a == b; }
create_array_c(NodeIdx, NODE_NULL, NodeIdxEq);

bool TraversedNodeEq(TraversedNode a, TraversedNode b) { return a.node_idx == b.node_idx; }
create_array_c(TraversedNode, (TraversedNode){.node_idx=NODE_NULL}, TraversedNodeEq);

int TraversedNodeArray_FindFirstByNodeIdx(TraversedNodeArray *array, size_t node_idx)
{
    if (array->count == 0)
        return -1;

    TraversedNode current;
    TraversedNodeArray_ForEachIndex(array, i, current)
        if (current.node_idx == node_idx)
            return i;
    return -1;
}

NodeIdxHashmap *NodeIdxHashmap_Create(size_t size)
{
    assert((size & (size-1)) == 0); // Ensure power of 2
    NodeIdxHashmap *h = malloc(sizeof(NodeIdxHashmap));
    *h = (NodeIdxHashmap) {
        .bucket_count = size,
        .buckets = malloc(size * sizeof(struct NodeIdxHashmapBucket))
    };
    memset(h->buckets, 0, sizeof(struct NodeIdxHashmapBucket) * size);
    return h;
}

size_t NodeIdxHashmap_Hash(NodeIdxHashmap *NodeIdxHashmap, char *key)
{
    assert(key);
    size_t hash = 0;
    size_t len = strlen(key);
    for (size_t i=0; i < len; i++)
        hash += key[i]; // @TODO: More robust hashing algorithm lol
    return (NodeIdxHashmap->bucket_count - 1) & hash;
}

bool NodeIdxHashmap_Get(NodeIdxHashmap *NodeIdxHashmap, char *key, NodeIdxArray **array)
{
    if (array)
        *array = NULL;
    
    size_t hash = NodeIdxHashmap_Hash(NodeIdxHashmap, key);
    
    for (
        struct NodeIdxHashmapBucket *bucket = NodeIdxHashmap->buckets + hash;
        bucket->key != NULL;
        bucket = bucket->pnext
    )
    {
        if (!strcmp(bucket->key, key))
        {
            if (array != NULL)
                *array = bucket->payload;
            return true;
        }

        if (!bucket->pnext)
            return false;
    }

    return false;
}

void NodeIdxHashmap_Remove(NodeIdxHashmap *NodeIdxHashmap, char *key)
{
    size_t hash = NodeIdxHashmap_Hash(NodeIdxHashmap, key);

    for (
        struct NodeIdxHashmapBucket *bucket = NodeIdxHashmap->buckets + hash;
        bucket != NULL && bucket->key != NULL;
        bucket = bucket->pnext
    )
    {
        if (!strcmp(bucket->key, key))
        {
            free(bucket->key);
            bucket->key = NULL;
            NodeIdxArray_Free(&bucket->payload);
            if (bucket->pnext)
            {
                struct NodeIdxHashmapBucket *to_free = bucket->pnext;
                memcpy(bucket, to_free, sizeof(struct NodeIdxHashmapBucket));
                free(to_free);
            }
            return;
        }
    }
}

void NodeIdxHashmap_AddNode(NodeIdxHashmap *NodeIdxHashmap, char *key, NodeIdx idx)
{
    size_t hash = NodeIdxHashmap_Hash(NodeIdxHashmap, key);

    struct NodeIdxHashmapBucket *bucket;
    for (
        bucket = NodeIdxHashmap->buckets + hash;
        bucket->key != NULL && strcmp(bucket->key, key);
        bucket = bucket->pnext
    )
    {
        if (!bucket->pnext)
        {
            bucket->pnext = malloc(sizeof(struct NodeIdxHashmapBucket));
            bucket = bucket->pnext;
            bucket->key = NULL;
            break;
        }
    }
    
    if (!bucket->key)
    {
        bucket->key = strdup(key);
        bucket->payload = NodeIdxArray_Create();
        bucket->pnext = NULL;
    }

    NodeIdxArray_Add(bucket->payload, idx);
}

void NodeIdxHashmap_FreeBuckets(struct NodeIdxHashmapBucket *bucket)
{
    if (!bucket)
        return;
    NodeIdxHashmap_FreeBuckets(bucket->pnext);
    free(bucket->key);
    NodeIdxArray_Free(&bucket->payload);
    free(bucket);
}

void NodeIdxHashmap_Free(NodeIdxHashmap **hashmap)
{
    for (size_t i=0; i < (*hashmap)->bucket_count; i++)
    {
        NodeIdxHashmap_FreeBuckets((*hashmap)->buckets[i].pnext);
        free((*hashmap)->buckets[i].key);
        NodeIdxArray_Free(&(*hashmap)->buckets[i].payload);
    }

    free((*hashmap)->buckets);
    free(*hashmap);
    *hashmap = NULL;
}

void KPM_FreeDependency(KPM_Dependency *dependency)
{
    free(dependency->id);
    dependency->id = NULL;
}

void KPM_FreeDependencyList(size_t dependency_count, KPM_Dependency *dependencies)
{
    for (size_t i=0; i < dependency_count; i++)
        KPM_FreeDependency(&dependencies[i]);
    
    free(dependencies);
}

/**
 * @brief Create a Dependency Graph object
 * 
 * @param graph Pointer to an empty graph struct to initialise
 * @param count Number of nodes to allocate in the graph object initially
 */
DependencyGraph *DepGraph_Create(int count)
{
    DependencyGraph *graph = malloc(sizeof(DependencyGraph));
    graph->nodeCount = 0;
    graph->nodes = NULL;
    graph->allocated = 0;
    graph->depmap = NodeIdxHashmap_Create(32);
    graph->targetmap = NodeIdxHashmap_Create(32);

    if (count != 0)
    {
        graph->nodes = malloc(sizeof(DepGraph_Node) * count);
        graph->allocated = count;
    }

    return graph;
}

/**
 * @brief Free a node object
 * 
 * @param node The node to free
 */
void DepGraph_FreeNode(DepGraph_Node *node)
{
    switch (node->gt.type)
    {
    case GT_DEPENDENCY:
        KPM_FreeDependency(&node->gt.dependency);
        break;
    case GT_INSTALL_TARGET:
        KPM_FreeInstallTarget(&node->gt.target);
        break;
    case GT_INSTALLED:
        KPM_FreeInstalledPackage(&node->gt.installed);
        break;
    }
    
    NodeIdxArray_Free(&node->connected);
}

/**
 * @brief Free a dependency graph and all the nodes in it
 * 
 * @param graph The graph to free
 */
void DepGraph_FreeGraph(DependencyGraph *graph)
{
    for (NodeIdx i=0; i < graph->nodeCount; i++)
        DepGraph_FreeNode(&graph->nodes[i]);

    NodeIdxHashmap_Free(&graph->depmap);
    NodeIdxHashmap_Free(&graph->targetmap);
    free(graph->nodes);
    free(graph);
}

/**
 * @brief Allocate more space for a dependency grpah
 * 
 * @param graph The dependency graph object
 * @param allocate How many nodes to expand it by
 */
void DepGraph_Extend(DependencyGraph *graph, int allocate)
{
    graph->allocated += allocate;
    graph->nodes = realloc(graph->nodes, sizeof(DepGraph_Node) * graph->allocated);
}

/**
 * @brief Add a node to the dependency graph
 * 
 * @param graph 
 * @param node 
 * @return NodeIndex_t 
 */
NodeIdx DepGraph_AddNode(DependencyGraph *graph, DepGraph_Node node)
{
    if (graph->nodeCount == graph->allocated)
        DepGraph_Extend(graph, graph->allocated/2 + 1); // ~1.5x growth factor

    graph->nodes[graph->nodeCount++] = node;

    if (node.gt.type == GT_DEPENDENCY)
        NodeIdxHashmap_AddNode(graph->depmap, DepGraph_GetTargetId(node.gt), graph->nodeCount-1);
    else
        NodeIdxHashmap_AddNode(graph->targetmap, DepGraph_GetTargetId(node.gt), graph->nodeCount-1);

    return graph->nodeCount-1;
}

SemVer DepGraph_GetTargetVersion(DepGraph_Target target)
{
    switch (target.type)
    {
    case GT_DEPENDENCY:
        return target.dependency.min_version;
    case GT_INSTALL_TARGET:
        return KPM_GetInstallTargetVersion(target.target);
    case  GT_INSTALLED:
        return target.installed.version;
    };
}

char *DepGraph_GetTargetId(DepGraph_Target target)
{
    switch (target.type)
    {
    case GT_DEPENDENCY:
        return target.dependency.id;
    case GT_INSTALL_TARGET:
        return KPM_GetInstallTargetId(target.target);
    case  GT_INSTALLED:
        return target.installed.id;
    };
}

/**
 * @brief Add a dependency to an artifact
 * 
 * @param graph 
 * @param firstNodeIndex 
 * @param nextNodeIndex 
 */
void DepGraph_AddTargetDep(DependencyGraph *graph, NodeIdx art_node_idx, NodeIdx dep_node_idx)
{
    NodeIdxArray_Add(graph->nodes[art_node_idx].connected, dep_node_idx);
}


void DepGraph_AddDepTarget(DependencyGraph *graph, NodeIdx dep_node_idx, NodeIdx target_node_idx)
{
    DepGraph_Node target_node = graph->nodes[target_node_idx];
    assert(graph->nodes[dep_node_idx].gt.type == GT_DEPENDENCY);
    assert(target_node.gt.type == GT_INSTALL_TARGET || target_node.gt.type == GT_INSTALLED);

    NodeIdxArray_ForEachIndex(graph->nodes[dep_node_idx].connected, i, current)
        if (current == target_node_idx)
            return;
    
    NodeIdx insertionIndex = graph->nodes[dep_node_idx].connected->count;
    for (; insertionIndex > 0; --insertionIndex)
    {
        DepGraph_Node prev_node = graph->nodes[graph->nodes[dep_node_idx].connected->items[insertionIndex - 1]];
        if (prev_node.gt.priority > target_node.gt.priority)
            break; // Insert here

        if (SemVerCmp(
            DepGraph_GetTargetVersion(prev_node.gt),
            DepGraph_GetTargetVersion(target_node.gt)
        ) > 0)
            break; // Insert here
    }
    
    NodeIdxArray_Insert(graph->nodes[dep_node_idx].connected, insertionIndex, target_node_idx);
}

/**
 * @brief Given a specified artifact, get the list of dependencies it needs
 * 
 * @param kpm 
 * @param target 
 * @param targetDependencyCount 
 * @param targetDependencies 
 * @return KPMResult 
 */
KPM_Result DepGraph_GetTargetDependencies(KPM *kpm, DepGraph_Target target, size_t *targetDependencyCount, KPM_Dependency **targetDependencies, KPMIO *kpmio)
{
    switch (target.type)
    {
    case GT_INSTALL_TARGET:
        if (target.target.type == INSTALL_ARTIFACT)
            return KPM_ListArtifactDependencies(kpm, target.target.artifact.repository, target.target.artifact.id, target.target.artifact.url, targetDependencyCount, targetDependencies);

        *targetDependencyCount = KPKG_GetDependencies(target.target.file, (KPKG_DependencyEntry**) targetDependencies);
        return KPM_OK;
    case GT_INSTALLED:
        return KPM_ListInstalledPackageDependencies(kpm, target.installed.id, targetDependencyCount, targetDependencies);
    case GT_DEPENDENCY:
        assert(false);
    };
}

void strcat_hd(char *dest, char *src, size_t *length, bool dry)
{
    *length += strlen(src);
    if (!dry)
        strcat(dest, src);
}

void node2str(DependencyGraph *graph, NodeIdx index, char **output, bool declaration)
{
    if (!declaration)
    {
        *output = asprintf_hd("%i", index);
        return;
    }
    
    DepGraph_Node node = graph->nodes[index];
    switch (node.gt.type) {
    case GT_DEPENDENCY:
        *output = asprintf_hd(
            "%i([\"(%i)\n%s\n%u.%u.%u to %u.%u.%u\"])",
            index,
            index,
            node.gt.dependency.id,
            node.gt.dependency.min_version.major,
            node.gt.dependency.min_version.minor,
            node.gt.dependency.min_version.patch,
            node.gt.dependency.max_version.major,
            node.gt.dependency.max_version.minor,
            node.gt.dependency.max_version.patch
        );
        break;
    case GT_INSTALL_TARGET:
        if (node.gt.target.type == INSTALL_ARTIFACT)
        {
            *output = asprintf_hd(
                "%i[\"(%i)\nART\n%s\n%s\n%u.%u.%u\n(P:%i)\"]",
                index,
                index,
                node.gt.target.artifact.repository,
                node.gt.target.artifact.id,
                node.gt.target.artifact.version.major,
                node.gt.target.artifact.version.minor,
                node.gt.target.artifact.version.patch,
                node.gt.priority
            );
        }
        else
        {
            *output = asprintf_hd(
                "%i[\"(%i)\nFILE\n(NO REPO)\n%s\n%u.%u.%u\n(P:%i)\"]",
                index,
                index,
                KPKG_GetId(node.gt.target.file),
                KPKG_GetVersion(node.gt.target.file).major,
                KPKG_GetVersion(node.gt.target.file).minor,
                KPKG_GetVersion(node.gt.target.file).patch,
                node.gt.priority
            );
        }
        break;
    case GT_INSTALLED:
        *output = asprintf_hd(
            "%i[\"(%i)\nINST\n%s\n%s\n%u.%u.%u\n(P:%i)\n(D:%i)\"]",
            index,
            index,
            node.gt.installed.repository,
            node.gt.installed.id,
            node.gt.installed.version.major,
            node.gt.installed.version.minor,
            node.gt.installed.version.patch,
            node.gt.priority,
            node.gt.installed.installed_as_dependency
        );
        break;
    }
}

int Internal_RenderGraph(DependencyGraph *graph, char *output, bool dry)
{
    size_t outputLength=0;
    strcat_hd(output, "flowchart TD\n", &outputLength, dry);

    for (NodeIdx i=0; i < graph->nodeCount; i++)
    {
        char *nodeName = NULL;
        node2str(graph, i, &nodeName, true);
        strcat_hd(output, "    ", &outputLength, dry);
        strcat_hd(output, nodeName, &outputLength, dry);
        strcat_hd(output, "\n", &outputLength, dry);
        free(nodeName);

        NodeIdxArray_ForEachIndex(graph->nodes[i].connected, j, connected_idx)
        {
            char *connectedName = NULL;
            node2str(graph, i, &nodeName, false);
            node2str(graph, connected_idx, &connectedName, false);
            strcat_hd(output, "    ", &outputLength, dry);
            strcat_hd(output, nodeName, &outputLength, dry);
            strcat_hd(output, " --> ", &outputLength, dry);
            strcat_hd(output, connectedName, &outputLength, dry);
            strcat_hd(output, "\n", &outputLength, dry);
            free(connectedName);
            free(nodeName);
        }
    }

    return outputLength;
}

void DepGraph_Render(DependencyGraph *graph, char **output)
{
    size_t targetSize = 1 + Internal_RenderGraph(graph, NULL, true);
    *output = malloc(targetSize);
    //memset(*output, 0, targetSize);
    *output[0] = '\0';
    Internal_RenderGraph(graph, *output, false);
}

NodeIdx DepGraph_CreateTargetNode(DependencyGraph *graph, KPM_InstallTarget target, GraphTargetPriority priority)
{
    return DepGraph_AddNode(graph, (DepGraph_Node) {
        .connected = NodeIdxArray_Create(),
        .gt = {
            .priority = priority,
            .type = GT_INSTALL_TARGET,
            .target = target
        }
    });
}

NodeIdx DepGraph_CreateInstalledNode(DependencyGraph *graph, KPM_InstalledPackage installed)
{
    DepGraph_Target gt = {
        .priority = GT_PRIORITY_INSTALLED,
        .type = GT_INSTALLED,
        .installed = installed
    };
    gt.installed.id = strdup(gt.installed.id);
    if (gt.installed.repository)
        gt.installed.repository = strdup(gt.installed.repository);
    gt.installed.name = strdup(gt.installed.name);
    gt.installed.author = strdup(gt.installed.author);
    gt.installed.description = strdup(gt.installed.description);
    gt.installed.category = strdup(gt.installed.category);
    if (gt.installed.subcategory)
        gt.installed.subcategory = strdup(gt.installed.subcategory);
    return DepGraph_AddNode(graph, (DepGraph_Node) {
        .connected = NodeIdxArray_Create(),
        .gt = gt
    });
}

NodeIdx DepGraph_CreateDependencyNode(DependencyGraph *graph, KPM_Dependency dependency)
{
    DepGraph_Target gt = {
        .priority = GT_PRIORITY_NONE,
        .type = GT_DEPENDENCY,
        .dependency = dependency
    };
    gt.dependency.id = strdup(gt.dependency.id);
    return DepGraph_AddNode(graph, (DepGraph_Node) {
        .connected = NodeIdxArray_Create(),
        .gt = gt
    });
}

NodeIdx DepGraph_FindDependency(DependencyGraph *graph, KPM_Dependency dep)
{
    NodeIdxArray *deps_found_array;
    NodeIdxHashmap_Get(graph->depmap, dep.id, &deps_found_array);
    if (!deps_found_array)
        return NODE_NULL;

    NodeIdxArray_ForEachIndex(deps_found_array, i, idx)
    {
        DepGraph_Node node = graph->nodes[idx];
        assert(node.gt.type == GT_DEPENDENCY);

        if (SemVerCmp(node.gt.dependency.min_version, dep.min_version))
            continue;

        if (SemVerCmp(node.gt.dependency.max_version, dep.max_version))
            continue;

        return idx;
    }
    return NODE_NULL;
}

NodeIdx DepGraph_FindTargetInGraph(DependencyGraph *graph, DepGraph_Target gt)
{
    NodeIdxArray *targets_found_array;
    NodeIdxHashmap_Get(graph->targetmap, DepGraph_GetTargetId(gt), &targets_found_array);
    if (!targets_found_array)
        return NODE_NULL;

    NodeIdxArray_ForEachIndex(targets_found_array, i, idx)
    {
        DepGraph_Node node = graph->nodes[idx];
        assert(node.gt.type != GT_DEPENDENCY);

        if (SemVerCmp(DepGraph_GetTargetVersion(gt), DepGraph_GetTargetVersion(node.gt)))
            continue;

        return idx;
    }

    return NODE_NULL;
}

NodeIdx DepGraph_FindArtifactInGraph(DependencyGraph *graph, KPM_Artifact artifact)
{
    NodeIdxArray *targets_found_array;
    NodeIdxHashmap_Get(graph->targetmap, artifact.id, &targets_found_array);
    if (!targets_found_array)
        return NODE_NULL;

    NodeIdxArray_ForEachIndex(targets_found_array, i, idx)
    {
        DepGraph_Node node = graph->nodes[idx];
        assert(node.gt.type != GT_DEPENDENCY);

        if (SemVerCmp(artifact.version, DepGraph_GetTargetVersion(node.gt)))
            continue;

        return idx;
    }

    return NODE_NULL;
}

void DepGraph_AddExistingTargetsToDependency(DependencyGraph *graph, NodeIdx dep_idx)
{
    assert(graph->nodes[dep_idx].gt.type == GT_DEPENDENCY);
    KPM_Dependency dep = graph->nodes[dep_idx].gt.dependency;

    NodeIdxArray *targets_found_array;
    NodeIdxHashmap_Get(graph->targetmap, dep.id, &targets_found_array);
    if (!targets_found_array)
        return;

    NodeIdxArray_ForEachIndex(targets_found_array, i, target_idx)
    {
        DepGraph_Node node = graph->nodes[target_idx];
        assert(node.gt.type != GT_DEPENDENCY);

        if (
            SemVerCmp(
                DepGraph_GetTargetVersion(node.gt),
                dep.min_version
            ) >= 0 &&
            SemVerCmp(
                DepGraph_GetTargetVersion(node.gt),
                dep.max_version
            ) < 0
        )
        {
            DepGraph_AddDepTarget(graph, dep_idx, target_idx);
        }
    }
}

void DepGraph_AddTargetToExistingDependencies(DependencyGraph *graph, NodeIdx target_idx)
{
    DepGraph_Node target_node = graph->nodes[target_idx];
    assert(target_node.gt.type != GT_DEPENDENCY);

    NodeIdxArray *dep_node_ids;
    NodeIdxHashmap_Get(graph->depmap, DepGraph_GetTargetId(target_node.gt), &dep_node_ids);
    if (!dep_node_ids)
        return;
    
    NodeIdxArray_ForEachIndex(dep_node_ids, i, dep_idx)
    {
        DepGraph_Node dep_node = graph->nodes[dep_idx];

        if (
            SemVerCmp(
                DepGraph_GetTargetVersion(target_node.gt),
                dep_node.gt.dependency.min_version
            ) >= 0 &&
            SemVerCmp(
                DepGraph_GetTargetVersion(target_node.gt),
                dep_node.gt.dependency.max_version
            ) < 0
        )
        {
            DepGraph_AddDepTarget(graph, dep_idx, target_idx);
        }
    }
}

bool DepGraph_FillGraphFromTarget(KPM *kpm, DependencyGraph *graph, NodeIdx target_node_id, KPMIO *kpmio)
{
    DepGraph_Target graph_target = graph->nodes[target_node_id].gt;
    assert(graph_target.type != GT_DEPENDENCY);

    DepGraph_AddTargetToExistingDependencies(graph, target_node_id);

    // Go through this target's own dependencies
    size_t dep_count;
    KPM_Dependency *dependencies;
    if (DepGraph_GetTargetDependencies(kpm, graph_target, &dep_count, &dependencies, kpmio) != KPM_OK)
    {
        kpmio->log(KPM_VERBOSITY_ERROR, "Could not get dependencies for target");
        return false;
    }

    for (int i=0; i < dep_count; i++)
    {
        KPM_Dependency dep = dependencies[i];

        // Check if this dependency already exists in the graph
        NodeIdx dep_found = DepGraph_FindDependency(graph, dep);
        if (dep_found != NODE_NULL)
        {
            DepGraph_AddTargetDep(graph, target_node_id, dep_found);
            continue;
        }

        // Gotta make AND POPULATE the dep node ourselves!
        NodeIdx dep_idx = DepGraph_CreateDependencyNode(graph, dep);
        DepGraph_AddTargetDep(graph, target_node_id, dep_idx);

        // For each target in the graph that fits, add it to our dependency
        DepGraph_AddExistingTargetsToDependency(graph, dep_idx);

        // Find all artifacts NOT in the graph that satisfy this dependency and recursively add them
        size_t artifact_count;
        KPM_Artifact *artifacts;
        KPM_Result res = KPM_ListPackageArtifacts(kpm, NULL, dep.id,  &artifact_count, &artifacts) != KPM_OK;
        if (res != KPM_OK || artifact_count == 0)
        {
            kpmio->log(KPM_VERBOSITY_ERROR, "Could not get artifacts for dependency %s", dep.id);
            KPM_FreeArtifactList(artifact_count, artifacts);
            KPM_FreeDependencyList(dep_count, dependencies);
            return false;
        }

        for (int j = 0; j < artifact_count; j++)
        {
            if (SemVerCmp(artifacts[j].version, dep.min_version) < 0 || SemVerCmp(artifacts[j].version, dep.max_version) >= 0)
                continue;

            NodeIdx existing_artifact = DepGraph_FindArtifactInGraph(graph, artifacts[j]);
            if (existing_artifact != NODE_NULL)
                continue;

            // This artifact is new, we should add it to the graph...
            NodeIdx idx = DepGraph_CreateTargetNode(
                graph,
                KPM_CreateInstallTargetArtifact(artifacts[j]),
                GT_PRIORITY_NONE
            );

            if (idx == NODE_NULL)
            {
                kpmio->log(KPM_VERBOSITY_ERROR, "Could not add node %s to graph", artifacts[j].id);
                KPM_FreeArtifactList(artifact_count, artifacts);
                KPM_FreeDependencyList(dep_count, dependencies);
                return false;
            }

            DepGraph_AddDepTarget(graph, dep_idx, idx);

            if (!DepGraph_FillGraphFromTarget(
                kpm,
                graph,
                idx,
                kpmio
            ))
            {
                kpmio->log(KPM_VERBOSITY_ERROR, "Could not fill graph for %s", artifacts[j].id);
                KPM_FreeArtifactList(artifact_count, artifacts);
                KPM_FreeDependencyList(dep_count, dependencies);
                return false;
            }
        }
        KPM_FreeArtifactList(artifact_count, artifacts);

        if (NodeIdxArray_Size(graph->nodes[dep_idx].connected) == 0)
        {
            kpmio->log(KPM_VERBOSITY_ERROR, "Could not find viable artifacts for dependency %s", dep.id);
            KPM_FreeDependencyList(dep_count, dependencies);
            return false;
        }
    }

    KPM_FreeDependencyList(dep_count, dependencies);
    return true;
}

void Resolver_FreeState(Resolver_State *state)
{
    TraversedNodeArray_Free(&state->traversed_nodes);
    free(state);
}

bool Resolver_Next(Resolver_State *state, KPMIO *kpmio)
{
    size_t current_traversed_node_idx = TraversedNodeArray_Size(state->traversed_nodes) - 1;
    size_t parent_traversed_node_idx = TraversedNodeArray_Get(state->traversed_nodes, current_traversed_node_idx).parent_traversed_idx;

    TraversedNode current_traversed_node;
    TraversedNode parent_traversed_node;
    while (parent_traversed_node_idx != -1)
    {
        current_traversed_node = TraversedNodeArray_Get(state->traversed_nodes, current_traversed_node_idx);
        parent_traversed_node = TraversedNodeArray_Get(state->traversed_nodes, parent_traversed_node_idx);
        kpmio->log(KPM_VERBOSITY_DEBUG, "[NEXT] %i/%i", current_traversed_node.node_idx, parent_traversed_node.node_idx);

        DepGraph_Node parent_node = state->graph->nodes[parent_traversed_node.node_idx];
        if (
            current_traversed_node.connected_idx == NodeIdxArray_Size(parent_node.connected) - 1 ||
            (
                // Check that the parent is the DEPENDENCY for this behaviour as Resolver_Next may be called when the last node is a DEPENDENCY if the DEPENDENCY is already resolved!
                parent_node.gt.type == GT_DEPENDENCY && // We should move up _regardless_ if we are the recently resolved ARTIFACT
                current_traversed_node.node_idx == TraversedNodeArray_Get(state->traversed_nodes, TraversedNodeArray_Size(state->traversed_nodes) - 1).node_idx
            )
        )
        {
            current_traversed_node_idx = parent_traversed_node_idx;
            parent_traversed_node_idx = parent_traversed_node.parent_traversed_idx;
            continue;
        }

        // Add node
        TraversedNodeArray_Add(state->traversed_nodes, (TraversedNode) {
            .connected_idx = current_traversed_node.connected_idx + 1,
            .node_idx = NodeIdxArray_Get(parent_node.connected, current_traversed_node.connected_idx + 1),
            .parent_traversed_idx = parent_traversed_node_idx
        });
        return true;
    }

    return false;
}

/**
 * @brief Backtrack the dependency graph. Last traversed node MUST be the conflicting dependency
 * 
 * @param graph 
 * @return true 
 * @return false 
 */
bool Resolver_Backtrack(Resolver_State *state, KPMIO *kpmio)
{
    kpmio->log(KPM_VERBOSITY_DEBUG, "Backtracking (%i)...");
    size_t target_dep_traversed_idx = TraversedNodeArray_Size(state->traversed_nodes) - 1;

    TraversedNode current;
    kpmio->log(KPM_VERBOSITY_DEBUG, "Intitial state:");
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio->log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);

    // Keep going up unless we hit the root...
    TraversedNode current_artifact_traversed;
    TraversedNode current_dep_traversed;
    while (--state->ttl)
    {
        current_dep_traversed = TraversedNodeArray_Get(state->traversed_nodes, target_dep_traversed_idx);
        DepGraph_Node conflict_dep_node = state->graph->nodes[current_dep_traversed.node_idx];
        assert(conflict_dep_node.gt.type == GT_DEPENDENCY);
        
        bool done = false;
        while (--state->ttl)
        {
            // We're trying to find another path
            current_artifact_traversed = TraversedNodeArray_Get(state->traversed_nodes, current_dep_traversed.parent_traversed_idx);
            current_dep_traversed = TraversedNodeArray_Get(state->traversed_nodes, current_artifact_traversed.parent_traversed_idx);
            kpmio->log(KPM_VERBOSITY_DEBUG, "Backtracking from %i", current_dep_traversed.node_idx);

            if (current_dep_traversed.parent_traversed_idx == -1)
            {
                kpmio->log(KPM_VERBOSITY_DEBUG, "uh oh... can't move up anymore!");
                break;
            }

            if (current_artifact_traversed.connected_idx == NodeIdxArray_Size(state->graph->nodes[current_dep_traversed.node_idx].connected) - 1)
                continue;

            // Oh goody, we have backtracked enough
            done = true;
            break;
        }

        if (done)
            break;

        kpmio->log(KPM_VERBOSITY_DEBUG, "Ok time to get the last instance of this dep");
        // Get the last resolved instance of this dependency
        TraversedNode current_traversed;
        size_t next_target = target_dep_traversed_idx;
        TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current_traversed)
        {
            DepGraph_Node node = state->graph->nodes[current_traversed.node_idx];
            if (node.gt.type != GT_DEPENDENCY)
                continue;

            if (i == target_dep_traversed_idx)
                break;

            if (strcmp(node.gt.dependency.id, conflict_dep_node.gt.dependency.id))
                continue;

            next_target = i;
            done = true;
        }
        target_dep_traversed_idx = next_target;

        if (!done)
        {
            current_dep_traversed = TraversedNodeArray_Get(state->traversed_nodes, target_dep_traversed_idx);
            kpmio->log(KPM_VERBOSITY_DEBUG, "Did we just reach the original? (%i)", current_dep_traversed.node_idx);
            TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current_traversed)
            {
                if (current_traversed.parent_traversed_idx == target_dep_traversed_idx)
                {
                    kpmio->log(KPM_VERBOSITY_DEBUG, "Found our resolved artifact - %i", current_traversed.node_idx);
                    if (current_traversed.connected_idx == NodeIdxArray_Size(state->graph->nodes[current_dep_traversed.node_idx].connected)-1)
                    {
                        kpmio->log(KPM_VERBOSITY_ERROR, "Could not find a suitable backtrack path for %i", current_dep_traversed.node_idx);
                        return false;
                    }

                    current_artifact_traversed = current_traversed;
                    break;
                }
            }

            break;
        }
    }

    kpmio->log(KPM_VERBOSITY_DEBUG, "Old state:");
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio->log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);
    NodeIdx connected_idx = current_artifact_traversed.connected_idx + 1;
    kpmio->log(KPM_VERBOSITY_DEBUG, "Replacing resolution with %i", NodeIdxArray_Get(state->graph->nodes[current_dep_traversed.node_idx].connected, connected_idx));
    TraversedNodeArray_Truncate(state->traversed_nodes, current_artifact_traversed.parent_traversed_idx + 1);
    TraversedNodeArray_Add(state->traversed_nodes, (TraversedNode) {
        .node_idx = NodeIdxArray_Get(state->graph->nodes[current_dep_traversed.node_idx].connected, connected_idx),
        .connected_idx = connected_idx,
        .parent_traversed_idx = current_artifact_traversed.parent_traversed_idx
    });
    kpmio->log(KPM_VERBOSITY_DEBUG, "New state:");
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio->log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);

    return true;
}

Resolver_State *Resolver_Resolve(DependencyGraph *graph, NodeIdx root, KPMIO *kpmio)
{
    Resolver_State *state = malloc(sizeof(Resolver_State));
    *state = (Resolver_State) {
        .graph = graph,
        .traversed_nodes = TraversedNodeArray_Create(),
        .ttl = graph->nodeCount * graph->nodeCount
    };

    TraversedNodeArray_Add(state->traversed_nodes, (TraversedNode) {
        .node_idx = root,
        .parent_traversed_idx = -1,
        .connected_idx = -1
    });

    while (--state->ttl)
    {
        const size_t current_node_traversed_idx = TraversedNodeArray_Size(state->traversed_nodes) - 1;
        const TraversedNode current_node_traversed = TraversedNodeArray_Get(state->traversed_nodes, current_node_traversed_idx);
        const DepGraph_Node current_node = state->graph->nodes[current_node_traversed.node_idx]; // Current node

        if (current_node.gt.type == GT_DEPENDENCY)
        {
            kpmio->log(KPM_VERBOSITY_DEBUG, "Resolving dependency (%i) %s %i.%i.%i - %i.%i.%i", current_node_traversed.node_idx, DepGraph_GetTargetId(current_node.gt), current_node.gt.dependency.min_version.major, current_node.gt.dependency.min_version.minor, current_node.gt.dependency.min_version.patch, current_node.gt.dependency.max_version.major, current_node.gt.dependency.max_version.minor, current_node.gt.dependency.max_version.patch);

            // Check if an existing resolution for this dependency id exists
            bool resolved = false;
            TraversedNode traversed_picked_target;
            TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, traversed_picked_target)
            {
                DepGraph_Node traversed_node = state->graph->nodes[traversed_picked_target.node_idx];
                if (traversed_node.gt.type == GT_DEPENDENCY)
                    continue;

                if (!strcmp(DepGraph_GetTargetId(traversed_node.gt), DepGraph_GetTargetId(current_node.gt)))
                {
                    kpmio->log(KPM_VERBOSITY_DEBUG, "Found existing resolution (%i) %s (%i.%i.%i)", traversed_picked_target.node_idx, DepGraph_GetTargetId(traversed_node.gt), DepGraph_GetTargetVersion(traversed_node.gt).major, DepGraph_GetTargetVersion(traversed_node.gt).minor, DepGraph_GetTargetVersion(traversed_node.gt).patch);
                    resolved = true;
                    break;
                }
            }

            if (resolved)
            {
                // Check if the previously picked can resolve this dep
                NodeIdx connected_idx = NodeIdxArray_FindFirst(current_node.connected, traversed_picked_target.node_idx);
                if (connected_idx != -1)
                {
                    if (!Resolver_Next(state, kpmio))
                        break;  // If there is no next after this empty target, we're done!
                    continue;
                }

                // Backtrack
                kpmio->log(KPM_VERBOSITY_DEBUG, "Conflict detected!");
                if (!Resolver_Backtrack(state, kpmio)) // @TODO: This -1 stuff is a bit of a gamble
                {
                    Resolver_FreeState(state);
                    return NULL; // Could not backtrack, resolution failure
                }
                continue;
            }
            
            // Pick first target
            TraversedNodeArray_Add(state->traversed_nodes, (TraversedNode) {
                .node_idx = NodeIdxArray_Get(current_node.connected, 0),
                .parent_traversed_idx = current_node_traversed_idx,
                .connected_idx = 0
            });
            continue;
        }

        // Target node
        kpmio->log(KPM_VERBOSITY_DEBUG, "Resolving target (%i) %s", current_node_traversed.node_idx, DepGraph_GetTargetId(current_node.gt));

        // Check if not previously traversed
        if (TraversedNodeArray_FindFirstByNodeIdx(state->traversed_nodes, current_node_traversed.node_idx) == current_node_traversed_idx)
        {
            if (NodeIdxArray_Size(current_node.connected) > 0)
            {
                kpmio->log(KPM_VERBOSITY_DEBUG, "Resolving target dependencies (%i)...", NodeIdxArray_Size(current_node.connected));
                TraversedNodeArray_Add(state->traversed_nodes, (TraversedNode) {
                    .node_idx = NodeIdxArray_Get(current_node.connected, 0),
                    .parent_traversed_idx = current_node_traversed_idx,
                    .connected_idx = 0
                });
                continue;
            }
        }

        // Empty target, move to next
        if (!Resolver_Next(state, kpmio))
            break; // If there is no next after this empty target, we're done!
    }

    if (state->ttl == 0)
    {
        kpmio->log(KPM_VERBOSITY_ERROR, "Resolver exploded. Graph may not be resolvable.");
        kpmio->log(KPM_VERBOSITY_ERROR, "Please report this to Hackerdude.");
        Resolver_FreeState(state);
        return NULL; // Resolution failure
    }

    kpmio->log(KPM_VERBOSITY_DEBUG, "Resolved in %i steps", (graph->nodeCount * graph->nodeCount) - state->ttl);
    return state;
}
