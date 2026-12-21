cubays_add_mod(cubays_bridge SOURCES ../src/mod.cpp ../src/pipe.cpp ../src/model.cpp LIBS advapi32 bcrypt)
target_compile_definitions(cubays_bridge PRIVATE BRIDGE_CLASSIC)
