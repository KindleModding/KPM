#include "dependencies.h"
#include "kpm.h"
#include "kpm_test_common.h"
#include "kpm_test_io.h"
#include "operation.h"
#include <stdlib.h>

int main(int argc, char *argv[])
{
    KPM *kpm = initialise_kpm_with_repos(argc, argv);
    sqlite3_exec(kpm->db, "DELETE FROM repositories WHERE id='kindlemodding';", NULL, NULL, NULL);
    char *cur_path = get_path(argc, argv);

    ASSERT_HD_KPM(KPM_UpdateIndex(kpm, &kpmio), KPM_OK);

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

    ASSERT_HD_KPM(AddInstalledPackagesToGraph(kpm, graph, root_idx, &kpmio), 0);

    // Test cyclic package
    KPM_Artifact artifact;
    ASSERT_HD_KPM(KPM_GetArtifact(kpm, "testrepo", "cyclicpackage", (SemVer){1,0,0}, &artifact), KPM_OK);
    KPM_InstallTarget target = KPM_CreateInstallTargetArtifact(artifact);
    KPM_FreeArtifact(&artifact);
    
    kpmio.log(KPM_VERBOSITY_DEBUG, "- Adding %s to graph", KPM_GetInstallTargetId(target));
    NodeIdx idx = DepGraph_CreateTargetNode(graph, target, GT_PRIORITY_EXPLICIT);
    DepGraph_AddDepTarget(graph, root_idx, idx);
    if (!DepGraph_FillGraphFromTarget(kpm, graph, idx, &kpmio))
    {
        kpmio.log(KPM_VERBOSITY_ERROR, "Could not fill graph for package.");
        return KPM_GENERIC_ERROR;
    }

    char *rendered = NULL;
    DepGraph_Render(graph, &rendered);
    if (!rendered)
    {
        kpmio.log(KPM_VERBOSITY_ERROR, "Could not render graph.");
        DepGraph_FreeGraph(graph);
        return KPM_GENERIC_ERROR;
    }
    kpmio.log(KPM_VERBOSITY_DEBUG, "Rendered dependency graph:\n%s", rendered);
    free(rendered);
    
    kpmio.log(KPM_VERBOSITY_DEBUG, "Solving dependency graph...");
    Resolver_State *state = Resolver_Resolve(graph, root_idx, &kpmio);
    ASSERT_HD(!state, false);
    kpmio.log(KPM_VERBOSITY_DEBUG, "Dumping state:");
    TraversedNode current;
    TraversedNodeArray_ForEachIndex(state->traversed_nodes, i, current)
        kpmio.log(KPM_VERBOSITY_DEBUG, "%i, %i", current.node_idx, current.parent_traversed_idx);
    Resolver_FreeState(state);
    DepGraph_FreeGraph(graph);

    KPM_Cleanup(kpm);
    free(cur_path);
}