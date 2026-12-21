# src/conga-routing/CMakeLists.txt

# Build the module
build_lib(
  LIBNAME conga-routing
  SOURCE_FILES
    model/ipv4-conga-routing.cc
    model/ipv4-conga-tag.cc
    helper/ipv4-conga-routing-helper.cc
  HEADER_FILES
    model/ipv4-conga-routing.h
    model/ipv4-conga-tag.h
    helper/ipv4-conga-routing-helper.h
  LIBRARIES_TO_LINK ${libinternet}
)

# Build the test library
build_lib(
  LIBNAME conga-routing-test
  SOURCE_FILES
    test/ipv4-conga-routing-test-suite.cc
  LIBRARIES_TO_LINK
    conga-routing
)

# Build the examples (if enabled)
if(NS3_ENABLE_EXAMPLES)
  build_example(
    NAME conga-simulation-large
    SOURCE_FILES examples/conga-simulation-large.cc
    LIBRARIES_TO_LINK conga-routing
  )
endif()
