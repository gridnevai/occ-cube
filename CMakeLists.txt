cmake_minimum_required(VERSION 3.21)

project(OccCube VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(WIN32)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)

# VTK сам по себе не используется, но его таргеты нужны Debian-пакету
# OpenCASCADE: в экспортированных целях (TKIVtkDraw) есть ссылки на VTK::*.
# Ubuntu-шный VTK собран с MPI, поэтому MPI ищем до VTK.
find_package(MPI COMPONENTS C CXX)
find_package(VTK REQUIRED COMPONENTS
    CommonCore
    FiltersGeneral
    ImagingCore
    InteractionStyle
    IOImage
    RenderingCore
    RenderingFreeType
    RenderingGL2PSOpenGL2
    RenderingOpenGL2
)

find_package(OpenCASCADE REQUIRED)
find_package(Eigen3 REQUIRED NO_MODULE)

qt_standard_project_setup()
set(CMAKE_AUTORCC ON)

# ---------------------------------------------------------------------------
# planegcs — 2D-солвер геометрических ограничений из FreeCAD (LGPL-2.1+).
# Собирается с C++20 из-за std::numbers; остальной проект остаётся на C++17.
# ---------------------------------------------------------------------------
add_library(planegcs STATIC
    third_party/planegcs/Constraints.cpp
    third_party/planegcs/GCS.cpp
    third_party/planegcs/Geo.cpp
    third_party/planegcs/SplineG2.cpp
    third_party/planegcs/SubSystem.cpp
    third_party/planegcs/qp_eq.cpp
    third_party/planegcs/Constraints.h
    third_party/planegcs/GCS.h
    third_party/planegcs/Geo.h
    third_party/planegcs/SplineG2.h
    third_party/planegcs/SubSystem.h
    third_party/planegcs/Util.h
    third_party/planegcs/qp_eq.h
    third_party/planegcs/SketcherGlobal.h
)
target_compile_features(planegcs PRIVATE cxx_std_20)
target_include_directories(planegcs PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/planegcs
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/freecad_compat
)
target_link_libraries(planegcs PUBLIC Eigen3::Eigen)
target_compile_definitions(planegcs PRIVATE EIGEN_NO_DEBUG)

# ---------------------------------------------------------------------------
# Ядро CAD: документ, тела, фичи, перестроение. Не зависит от Qt Widgets.
# ---------------------------------------------------------------------------
add_library(occcad_core STATIC
    src/core/Types.h
    src/core/Log.h
    src/core/Log.cpp
    src/core/Parameters.h
    src/core/Parameters.cpp
    src/core/RebuildResult.h
    src/core/RebuildContext.h
    src/core/Feature.h
    src/core/Feature.cpp
    src/core/FeatureRegistry.h
    src/core/FeatureRegistry.cpp
    src/core/Body.h
    src/core/Body.cpp
    src/core/Document.h
    src/core/Document.cpp
    src/core/Sketch.h
    src/core/Sketch.cpp
    src/core/SketchPlane.h
    src/core/SketchPlane.cpp
    src/core/ShapeIO.h
    src/core/ShapeIO.cpp
    src/core/TopoNaming.h
    src/core/TopoNaming.cpp
    src/core/TopoHistory.h
    src/core/TopoHistory.cpp
    src/core/OcafHistory.h
    src/core/OcafHistory.cpp
    src/core/OcafLinks.h
    src/core/OcafLinks.cpp
    src/core/OcafUndo.h
    src/core/OcafUndo.cpp
    src/core/Measure.h
    src/core/Measure.cpp
    src/core/features/BoxFeature.h
    src/core/features/BoxFeature.cpp
    src/core/features/ExtrudeFeature.h
    src/core/features/ExtrudeFeature.cpp
    src/core/features/BooleanFeature.h
    src/core/features/BooleanFeature.cpp
    src/core/features/BooleanUtils.h
    src/core/features/BooleanUtils.cpp
    src/core/features/FilletFeature.h
    src/core/features/FilletFeature.cpp
    src/core/features/PatternFeature.h
    src/core/features/PatternFeature.cpp
    src/core/features/ImportedFeature.h
    src/core/features/ImportedFeature.cpp
)
target_include_directories(occcad_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${OpenCASCADE_INCLUDE_DIR}
)
target_link_libraries(occcad_core PUBLIC
    Qt6::Core
    ${OpenCASCADE_LIBRARIES}
    planegcs
)

# ---------------------------------------------------------------------------
# Приложение: Qt Widgets + 3D-вид OpenCASCADE.
# ---------------------------------------------------------------------------
qt_add_executable(occcube
    resources.qrc
    src/main.cpp
    src/ui/mainwindow.cpp
    src/ui/mainwindow.h
    src/ui/constraintdialog.cpp
    src/ui/constraintdialog.h
    src/ui/exchangesettingsdialog.cpp
    src/ui/exchangesettingsdialog.h
    src/ui/extrudeeditdialog.cpp
    src/ui/extrudeeditdialog.h
    src/ui/featureeditdialog.cpp
    src/ui/featureeditdialog.h
    src/ui/extrudedialog.cpp
    src/ui/extrudedialog.h
    src/ui/patterndialog.cpp
    src/ui/patterndialog.h
    src/ui/occtview.cpp
    src/ui/occtview.h
    src/ui/occtwindow.cpp
    src/ui/occtwindow.h
)

target_link_libraries(occcube PRIVATE
    Qt6::Widgets
    occcad_core
)

set_target_properties(occcube PROPERTIES
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE ON
)

# ---------------------------------------------------------------------------
# Тесты ядра (без графики).
# ---------------------------------------------------------------------------
enable_testing()

add_executable(occcad_core_tests
    tests/test_document.cpp
)
target_link_libraries(occcad_core_tests PRIVATE occcad_core)

add_test(NAME occcad_core_tests COMMAND occcad_core_tests)

add_executable(occcad_sketch_tests
    tests/test_sketch.cpp
)
target_link_libraries(occcad_sketch_tests PRIVATE occcad_core)

add_test(NAME occcad_sketch_tests COMMAND occcad_sketch_tests)

add_executable(occcad_extrude_tests
    tests/test_extrude.cpp
)
target_link_libraries(occcad_extrude_tests PRIVATE occcad_core)

add_test(NAME occcad_extrude_tests COMMAND occcad_extrude_tests)

add_executable(occcad_boolean_tests
    tests/test_boolean.cpp
)
target_link_libraries(occcad_boolean_tests PRIVATE occcad_core)

add_test(NAME occcad_boolean_tests COMMAND occcad_boolean_tests)

add_executable(occcad_persistence_tests
    tests/test_persistence.cpp
)
target_link_libraries(occcad_persistence_tests PRIVATE occcad_core)

add_test(NAME occcad_persistence_tests COMMAND occcad_persistence_tests)

add_executable(occcad_fillet_edges_tests
    tests/test_fillet_edges.cpp
)
target_link_libraries(occcad_fillet_edges_tests PRIVATE occcad_core)

add_test(NAME occcad_fillet_edges_tests COMMAND occcad_fillet_edges_tests)

add_executable(occcad_arcs_tests
    tests/test_arcs.cpp
)
target_link_libraries(occcad_arcs_tests PRIVATE occcad_core)

add_test(NAME occcad_arcs_tests COMMAND occcad_arcs_tests)

add_executable(occcad_sketch_plane_tests
    tests/test_sketch_plane.cpp
)
target_link_libraries(occcad_sketch_plane_tests PRIVATE occcad_core)

add_test(NAME occcad_sketch_plane_tests COMMAND occcad_sketch_plane_tests)

add_executable(occcad_face_bound_sketch_tests
    tests/test_face_bound_sketch.cpp
)
target_link_libraries(occcad_face_bound_sketch_tests PRIVATE occcad_core)

add_test(NAME occcad_face_bound_sketch_tests COMMAND occcad_face_bound_sketch_tests)

add_executable(occcad_exchange_tests
    tests/test_exchange.cpp
)
target_link_libraries(occcad_exchange_tests PRIVATE occcad_core)

add_test(NAME occcad_exchange_tests COMMAND occcad_exchange_tests)

add_executable(occcad_topo_naming_tests
    tests/test_topo_naming.cpp
)
target_link_libraries(occcad_topo_naming_tests PRIVATE occcad_core)

add_test(NAME occcad_topo_naming_tests COMMAND occcad_topo_naming_tests)

add_executable(occcad_constraint_tests
    tests/test_constraints.cpp
)
target_link_libraries(occcad_constraint_tests PRIVATE occcad_core)

add_test(NAME occcad_constraint_tests COMMAND occcad_constraint_tests)

add_executable(occcad_arc_constraint_tests
    tests/test_arc_constraints.cpp
)
target_link_libraries(occcad_arc_constraint_tests PRIVATE occcad_core)

add_test(NAME occcad_arc_constraint_tests COMMAND occcad_arc_constraint_tests)

add_executable(occcad_spline_tests
    tests/test_splines.cpp
)
target_link_libraries(occcad_spline_tests PRIVATE occcad_core)

add_test(NAME occcad_spline_tests COMMAND occcad_spline_tests)

add_executable(occcad_spline_constraint_tests
    tests/test_spline_constraints.cpp
)
target_link_libraries(occcad_spline_constraint_tests PRIVATE occcad_core)

add_test(NAME occcad_spline_constraint_tests COMMAND occcad_spline_constraint_tests)

add_executable(occcad_spline_continuity_tests
    tests/test_spline_continuity.cpp
)
target_link_libraries(occcad_spline_continuity_tests PRIVATE occcad_core)

add_test(NAME occcad_spline_continuity_tests COMMAND occcad_spline_continuity_tests)

add_executable(occcad_measure_tests
    tests/test_measure.cpp
)
target_link_libraries(occcad_measure_tests PRIVATE occcad_core)

add_test(NAME occcad_measure_tests COMMAND occcad_measure_tests)

add_executable(occcad_topo_history_tests
    tests/test_topo_history.cpp
)
target_link_libraries(occcad_topo_history_tests PRIVATE occcad_core)

add_test(NAME occcad_topo_history_tests COMMAND occcad_topo_history_tests)

add_executable(occcad_islands_tests
    tests/test_islands.cpp
)
target_link_libraries(occcad_islands_tests PRIVATE occcad_core)

add_test(NAME occcad_islands_tests COMMAND occcad_islands_tests)

add_executable(occcad_pattern_tests
    tests/test_patterns.cpp
)
target_link_libraries(occcad_pattern_tests PRIVATE occcad_core)

add_test(NAME occcad_pattern_tests COMMAND occcad_pattern_tests)

add_executable(occcad_exchange_settings_tests
    tests/test_exchange_settings.cpp
)
target_link_libraries(occcad_exchange_settings_tests PRIVATE occcad_core)

add_test(NAME occcad_exchange_settings_tests COMMAND occcad_exchange_settings_tests)

add_executable(occcad_step_metadata_tests
    tests/test_step_metadata.cpp
)
target_link_libraries(occcad_step_metadata_tests PRIVATE occcad_core)

add_test(NAME occcad_step_metadata_tests COMMAND occcad_step_metadata_tests)

add_executable(occcad_topo_json_tests
    tests/test_topo_json.cpp
)
target_link_libraries(occcad_topo_json_tests PRIVATE occcad_core)

add_test(NAME occcad_topo_json_tests COMMAND occcad_topo_json_tests)

add_executable(occcad_ocaf_naming_tests
    tests/test_ocaf_naming.cpp
)
target_link_libraries(occcad_ocaf_naming_tests PRIVATE occcad_core)

add_test(NAME occcad_ocaf_naming_tests COMMAND occcad_ocaf_naming_tests)

add_executable(occcad_ocaf_sketch_tests
    tests/test_ocaf_sketch.cpp
)
target_link_libraries(occcad_ocaf_sketch_tests PRIVATE occcad_core)

add_test(NAME occcad_ocaf_sketch_tests COMMAND occcad_ocaf_sketch_tests)

add_executable(occcad_ocaf_undo_tests
    tests/test_ocaf_undo.cpp
)
target_link_libraries(occcad_ocaf_undo_tests PRIVATE occcad_core)

add_test(NAME occcad_ocaf_undo_tests COMMAND occcad_ocaf_undo_tests)
