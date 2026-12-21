
# Recursively collect all header files from the current directory
file(GLOB_RECURSE HEADER_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} *.hpp *.h)

# Recursively collect all source files from the current directory
file(GLOB_RECURSE SOURCE_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} *.cpp)

set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS TRUE)

#set(THERMOFUN_SHARED_LIB ${PROJECT_NAME}${SUFFIX_SHARED_LIBS})
#set(THERMOFUN_STATIC_LIB ${PROJECT_NAME}${SUFFIX_STATIC_LIBS})

# The constants of the methods: each file of Methods/ParameterSets goes into the library as bytes, so that they need no path when the library runs
file(GLOB PARAMETER_SET_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Methods/ParameterSets/*.yaml)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PARAMETER_SET_FILES})
set(PARAMETER_SET_ARRAYS "")
set(PARAMETER_SET_ROWS "")
set(PARAMETER_SET_COUNT 0)
foreach(file ${PARAMETER_SET_FILES})
    get_filename_component(name ${file} NAME)
    file(READ ${file} hex HEX)
    string(LENGTH "${hex}" length)
    math(EXPR bytes "${length} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
    string(APPEND PARAMETER_SET_ARRAYS "const unsigned char file_${PARAMETER_SET_COUNT}[] = {${hex}};\n")
    string(APPEND PARAMETER_SET_ROWS "    {\"${name}\", file_${PARAMETER_SET_COUNT}, ${bytes}},\n")
    math(EXPR PARAMETER_SET_COUNT "${PARAMETER_SET_COUNT} + 1")
endforeach()

# The constants of physics are chosen at run time (engine option physical_constants), from the parameter sets above

# The templates of tables go into the library in the same way
file(GLOB TABLE_TEMPLATE_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Batch/Templates/*.yaml)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${TABLE_TEMPLATE_FILES})
set(TABLE_TEMPLATE_ARRAYS "")
set(TABLE_TEMPLATE_ROWS "")
set(TABLE_TEMPLATE_COUNT 0)
foreach(file ${TABLE_TEMPLATE_FILES})
    get_filename_component(name ${file} NAME)
    file(READ ${file} hex HEX)
    string(LENGTH "${hex}" length)
    math(EXPR bytes "${length} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
    string(APPEND TABLE_TEMPLATE_ARRAYS "const unsigned char template_${TABLE_TEMPLATE_COUNT}[] = {${hex}};\n")
    string(APPEND TABLE_TEMPLATE_ROWS "    {\"${name}\", template_${TABLE_TEMPLATE_COUNT}, ${bytes}},\n")
    math(EXPR TABLE_TEMPLATE_COUNT "${TABLE_TEMPLATE_COUNT} + 1")
endforeach()

# The templates of records (RecordTemplates.h) too
file(GLOB RECORD_TEMPLATE_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/IO/V2/Templates/*.yaml)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${RECORD_TEMPLATE_FILES})
set(RECORD_TEMPLATE_ARRAYS "")
set(RECORD_TEMPLATE_ROWS "")
set(RECORD_TEMPLATE_COUNT 0)
foreach(file ${RECORD_TEMPLATE_FILES})
    get_filename_component(name ${file} NAME)
    file(READ ${file} hex HEX)
    string(LENGTH "${hex}" length)
    math(EXPR bytes "${length} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
    string(APPEND RECORD_TEMPLATE_ARRAYS "const unsigned char record_template_${RECORD_TEMPLATE_COUNT}[] = {${hex}};\n")
    string(APPEND RECORD_TEMPLATE_ROWS "    {\"${name}\", record_template_${RECORD_TEMPLATE_COUNT}, ${bytes}},\n")
    math(EXPR RECORD_TEMPLATE_COUNT "${RECORD_TEMPLATE_COUNT} + 1")
endforeach()

set(PARAMETER_SET_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/BuiltinParameterFiles.cpp)
file(CONFIGURE OUTPUT ${PARAMETER_SET_SOURCE} CONTENT "// Generated from Methods/ParameterSets: do not edit.
namespace ThermoFun::model::detail {
struct BuiltinFile { const char* name; const unsigned char* text; unsigned long size; };
namespace { @PARAMETER_SET_ARRAYS@ }
extern const BuiltinFile builtin_parameter_files[] = {
@PARAMETER_SET_ROWS@};
extern const unsigned long builtin_parameter_file_count = @PARAMETER_SET_COUNT@;
namespace { @TABLE_TEMPLATE_ARRAYS@ }
extern const BuiltinFile builtin_table_templates[] = {
@TABLE_TEMPLATE_ROWS@};
extern const unsigned long builtin_table_template_count = @TABLE_TEMPLATE_COUNT@;
namespace { @RECORD_TEMPLATE_ARRAYS@ }
extern const BuiltinFile builtin_record_templates[] = {
@RECORD_TEMPLATE_ROWS@};
extern const unsigned long builtin_record_template_count = @RECORD_TEMPLATE_COUNT@;
}
" @ONLY)

# Create a library using the collected source files
add_library(ThermoFun ${HEADER_FILES} ${SOURCE_FILES} ${PARAMETER_SET_SOURCE})

# Add aliases for ThermoFun shared and static libraries
add_library(ThermoFun::ThermoFun ALIAS ThermoFun)

# The headers need C++20, also in the code of a user of the library
target_compile_features(ThermoFun PUBLIC cxx_std_20)

# Link ThermoFun against all required dependencies
target_link_libraries(ThermoFun PUBLIC ChemicalFun::ChemicalFun)
# ThermoFun includes spdlog itself (Common/Exception.h): link it, and fmt with it, not only through ChemicalFun (review N9)
#if(USE_SPDLOG_PRECOMPILED AND TARGET spdlog::spdlog)
#    target_link_libraries(ThermoFun PUBLIC spdlog::spdlog_header_only)
#endif()
target_link_libraries(ThermoFun PUBLIC
    $<BUILD_INTERFACE:autodiff::autodiff>
    $<INSTALL_INTERFACE:autodiff::autodiff>)

set_source_files_properties(ThermoEngine.cpp PROPERTIES COMPILE_DEFINITIONS "THERMOFUN_VERSION_STRING=\"${PROJECT_VERSION}\"")

# rapidyaml: only IO/Yaml/Yaml.cpp includes it, and its symbols stay inside the library
set_source_files_properties(IO/Yaml/Yaml.cpp PROPERTIES
    INCLUDE_DIRECTORIES ${PROJECT_SOURCE_DIR}/third_party/rapidyaml
    COMPILE_OPTIONS "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-fvisibility=hidden>")

# Specify the include directories of the library target
target_include_directories(ThermoFun
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

# Create install target for library
install(TARGETS ThermoFun
    EXPORT ThermoFunTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT libraries
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT libraries
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT libraries)

# Install debug symbols
if(MSVC)
    install(
        FILES $<TARGET_PDB_FILE:ThermoFun>
        DESTINATION ${CMAKE_INSTALL_BINDIR}
        COMPONENT libraries
        OPTIONAL
    )
endif()

# Symbolic methods need SymEngine, only inside the library
if(TFUN_USE_SYMENGINE)
    # SymEngineConfig.cmake (conda-forge) asks for cmake_minimum_required below 3.5, which CMake 4 refuses: give that call a
    # minimum, here only (the variable is set for this directory scope and removed after the call)
    if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
        set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
        find_package(SymEngine REQUIRED)
        unset(CMAKE_POLICY_VERSION_MINIMUM)
    else()
        find_package(SymEngine REQUIRED)
    endif()
    target_include_directories(ThermoFun PRIVATE ${SYMENGINE_INCLUDE_DIRS})
    target_link_libraries(ThermoFun PRIVATE ${SYMENGINE_LIBRARIES})
    target_compile_definitions(ThermoFun PRIVATE TFUN_WITH_SYMENGINE=1)
endif()

# Install the header files preserving the directory hierarchy
# (the folders "detail" hold headers that use nlohmann_json; they are not installed, nor the inside of the engine)
# The public headers and what they include (PublicHeaders.cmake, checked by tests/layers/public_headers.py); the other
# headers are inside the library and are not installed
include(${CMAKE_CURRENT_SOURCE_DIR}/PublicHeaders.cmake)
foreach(header ${THERMOFUN_PUBLIC_HEADERS})
    get_filename_component(folder ${header} DIRECTORY)
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/${header} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ThermoFun/${folder} COMPONENT headers)
endforeach()
# The constants of the methods and the templates of tables, to read (the library has them built in)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/ThermoFun
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT headers
    FILES_MATCHING PATTERN "*.yaml" PATTERN "README.md" PATTERN "thermohub.schema.json"
    PATTERN "detail" EXCLUDE)
