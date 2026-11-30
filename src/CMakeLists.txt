set(target_name uet_rpes_cluster)

add_executable(${target_name}
  main_cluster_topology.cc
  rpes_endpoint.cc
  rpes_header.cc
)

target_link_libraries(${target_name}
  ${libcore}
  ${libnetwork}
  ${libinternet}
  ${libpoint-to-point}
  ${libtraffic-control}
  ${libapplications}
)

set_target_properties(${target_name} PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/scratch/uet_rpes_cluster"
)
