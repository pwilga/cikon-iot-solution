# The per-light command and entity lists come from the driver's generated header, so they line up
# with its own table by construction rather than by being kept in step by hand.

idf_component_register(
    SRCS
        "light_adapter.c"
    INCLUDE_DIRS
        "include"
)

# It registers itself, nothing calls it by name: without this the linker leaves it out
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u light_adapter")
