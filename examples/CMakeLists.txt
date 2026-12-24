# Every example is built and executed by CTest (label "examples") so that
# documented code cannot silently rot.

function(atlas_add_example name source)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE Atlas::atlas)
  atlas_configure_target(${name})
  if(ATLAS_BUILD_TESTS)
    add_test(NAME example.${name} COMMAND ${name})
    set_tests_properties(example.${name} PROPERTIES LABELS examples TIMEOUT 120)
  endif()
endfunction()

atlas_add_example(hello_atlas runtime/hello_atlas.cpp)
atlas_add_example(parallel_loops runtime/parallel_loops.cpp)
atlas_add_example(task_graph_pipeline runtime/task_graph_pipeline.cpp)
atlas_add_example(memory_pools runtime/memory_pools.cpp)
atlas_add_example(poisson_cg numerical/poisson_cg.cpp)
atlas_add_example(cg_residual_csv numerical/cg_residual_csv.cpp)
atlas_add_example(dense_gemm numerical/dense_gemm.cpp)
atlas_add_example(graph_analytics graph/graph_analytics.cpp)
atlas_add_example(profiled_pipeline advanced/profiled_pipeline.cpp)
atlas_add_example(dataflow advanced/dataflow.cpp)
atlas_add_example(scientific numerical/scientific.cpp)
