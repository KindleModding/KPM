#include "dependencies.h"
#include "kpm.h"
#include "kpm_test_common.h"
#include "kpm_test_io.h"
#include "operation.h"
#include <stdlib.h>

DependencyGraph *SetupGraph(KPM *kpm, char *repository_id, char *package_id, SemVer version)
{
    DependencyGraph *graph = DepGraph_Create(0);
    NodeIdx root_idx = DepGraph_AddNode(graph, (DepGraph_Node) {
        .connected = NodeIdxArray_Create(),
        .gt = {
            .type = GT_DEPENDENCY,
            .priority = GT_PRIORITY_EXPLICIT,
            .dependency = {
                .id = strdup(""),
                .min_version = { 0, 0, 0 },
                .max_version = { 0, 0, 0 }
            }
        }
    });
    ASSERT_HD(root_idx, 0);
    ASSERT_HD_KPM(AddInstalledPackagesToGraph(kpm, graph, root_idx, &kpmio), 0);

    // Test cyclic package
    KPM_Artifact artifact;
    ASSERT_HD_KPM(KPM_GetArtifact(kpm, repository_id, package_id, version, &artifact), KPM_OK);
    KPM_InstallTarget target = KPM_CreateInstallTargetArtifact(artifact);
    KPM_FreeArtifact(&artifact);
    
    kpmio.log(KPM_VERBOSITY_DEBUG, "- Adding %s to graph", KPM_GetInstallTargetId(target));
    NodeIdx idx = DepGraph_CreateTargetNode(graph, target, GT_PRIORITY_EXPLICIT);
    DepGraph_AddDepTarget(graph, root_idx, idx);
    ASSERT_HD(DepGraph_FillGraphFromTarget(kpm, graph, idx, &kpmio), true);

    char *rendered;
    DepGraph_Render(graph, &rendered);
    ASSERT_HD(!rendered, false);
    kpmio.log(KPM_VERBOSITY_DEBUG, "Rendered dependency graph:\n%s", rendered);
    free(rendered);
    return graph;
}

int main(int argc, char *argv[])
{
    KPM *kpm = initialise_kpm_with_repos(argc, argv);
    sqlite3_exec(kpm->db, "DELETE FROM repositories WHERE id='kindlemodding';", NULL, NULL, NULL);
    char *cur_path = get_path(argc, argv);

    ASSERT_HD_KPM(KPM_UpdateIndex(kpm, &kpmio), KPM_OK);

    
    DependencyGraph *graph = SetupGraph(kpm, "testrepo", "cyclicpackage", (SemVer){1,0,0});
    Resolver_State *state = Resolver_Resolve(graph, 0, &kpmio);
    ASSERT_HD(!state, false);
    TraversedNode current;
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio.log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);
    
    for (int i=0; i <= 8; i++)
        ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, i).node_idx, i);
    Resolver_FreeState(state);
    DepGraph_FreeGraph(graph);

    

    // Test 123
    graph = SetupGraph(kpm, "testrepo", "testpackage", (SemVer){1,2,3});
    state = Resolver_Resolve(graph, 0, &kpmio);
    ASSERT_HD(!state, false);
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio.log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);
    
    for (int i=0; i <= 1; i++)
        ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, i).node_idx, i);
    Resolver_FreeState(state);
    DepGraph_FreeGraph(graph);



    // Test evil1
    graph = SetupGraph(kpm, "testrepo", "evil1", (SemVer){1,0,0});
    state = Resolver_Resolve(graph, 0, &kpmio);
    ASSERT_HD(!state, false);
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio.log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);
    
    for (int i=0; i <= 15; i++)
        ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, i).node_idx, i);
    ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, 16).node_idx, 20);
    ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, 17).node_idx, 21);
    Resolver_FreeState(state);
    DepGraph_FreeGraph(graph);



    // Test backtracking
    graph = SetupGraph(kpm, "testrepo", "backtrack", (SemVer){1,0,0});
    state = Resolver_Resolve(graph, 0, &kpmio);
    ASSERT_HD(!state, false);
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio.log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);
    
    for (int i=0; i <= 4; i++)
        ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, i).node_idx, i);
    ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, 5).node_idx, 12);
    ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, 6).node_idx, 14);
    ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, 7).node_idx, 15);
    ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, 8).node_idx, 16);
    ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, 9).node_idx, 17);
    ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, 10).node_idx, 18);
    ASSERT_HD(TraversedNodeArray_Get(state->traversed_nodes, 11).node_idx, 19);
    Resolver_FreeState(state);
    DepGraph_FreeGraph(graph);



    // Test evil2
    NodeIdx expected[] = {
        0, 1, 2, 3, 4, 5, 6,
        14,
        16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37,
        42, 43, 44, 45
    };
    graph = SetupGraph(kpm, "testrepo", "evil2", (SemVer){1,0,0});
    state = Resolver_Resolve(graph, 0, &kpmio);
    ASSERT_HD(!state, false);
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio.log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);

    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        ASSERT_HD(current.node_idx, expected[i]);
    
    Resolver_FreeState(state);
    DepGraph_FreeGraph(graph);



    // Test backtrack2
    NodeIdx expected2[] = {
        0, 1, 2, 3, 4, 5, 6,
        15, 16, 17, 18, 19, 20, 21, 22, 23, 24
    };
    graph = SetupGraph(kpm, "testrepo", "backtrack2", (SemVer){1,0,0});
    state = Resolver_Resolve(graph, 0, &kpmio);
    ASSERT_HD(!state, false);
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio.log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);

    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        ASSERT_HD(current.node_idx, expected2[i]);
    
    Resolver_FreeState(state);
    DepGraph_FreeGraph(graph);



    // Test backtrack3
    NodeIdx expected3[] = {
        0, 1, 2,
        11, 12,
        14,
        17, 18, 19
    };
    graph = SetupGraph(kpm, "testrepo", "backtrack3", (SemVer){1,0,0});
    state = Resolver_Resolve(graph, 0, &kpmio);
    ASSERT_HD(!state, false);
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio.log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);

    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        ASSERT_HD(current.node_idx, expected3[i]);
    
    Resolver_FreeState(state);
    DepGraph_FreeGraph(graph);



    // Test evil3
    NodeIdx evil3[] = {
        0, 1, 2, 3, 4,
        13, 14,
        17,
        19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37,
        42, 43, 44, 45,
        51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63,
        22
    };
    graph = SetupGraph(kpm, "testrepo", "evil3", (SemVer){1,0,0});
    state = Resolver_Resolve(graph, 0, &kpmio);
    ASSERT_HD(!state, false);
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio.log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);

    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        ASSERT_HD(current.node_idx, evil3[i]);
    
    Resolver_FreeState(state);
    DepGraph_FreeGraph(graph);




    KPM_Cleanup(kpm);
    free(cur_path);
}