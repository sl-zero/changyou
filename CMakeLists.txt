cmake_minimum_required(VERSION 3.21)
project(changyou VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Svg Concurrent)
qt_standard_project_setup()

qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

set_source_files_properties(qml/theme/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# Vendored miniz (MIT) provides the zip reader/writer used by BackupService.
# Build only the library; no examples, fuzzers, or install rules.
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
set(INSTALL_PROJECT OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/miniz EXCLUDE_FROM_ALL)

# Pure C++/Win32 core layer. It must not include Qt headers.
add_library(changyou_core STATIC
  src/core/BackupService.cpp
  src/core/LibraryStore.cpp
  src/core/SettingsStore.cpp
  src/core/Ids.cpp
  src/core/TimeUtils.cpp
  src/core/PathUtils.cpp
  src/core/Logger.cpp
  src/core/GameLibrary.cpp
  src/core/ExeScanner.cpp
  src/core/SaveLocator.cpp
  src/core/SaveSnapshot.cpp
  src/core/SaveWatch.cpp
  src/core/ProcessLauncher.cpp)
# third_party provides the vendored nlohmann/json single header.
target_include_directories(changyou_core PUBLIC src third_party)
target_compile_definitions(changyou_core PUBLIC CHANGYOU_VERSION="${PROJECT_VERSION}")
# Core APIs use UTF-8 strings; keep source and execution charsets UTF-8.
target_compile_options(changyou_core PUBLIC $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(changyou_core PUBLIC shell32 ole32 version miniz)

# Runtime metadata, save archives and Windows resources share one version.
set(CHANGYOU_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/changyou.ico")
set(CHANGYOU_MANIFEST_PATH "${CMAKE_CURRENT_BINARY_DIR}/changyou.manifest")
configure_file(src/app/changyou.manifest.in "${CHANGYOU_MANIFEST_PATH}" @ONLY)
configure_file(src/app/changyou.rc.in
  "${CMAKE_CURRENT_BINARY_DIR}/changyou.rc" @ONLY)

qt_add_executable(changyou WIN32
  "${CMAKE_CURRENT_BINARY_DIR}/changyou.rc"
  src/app/main.cpp
  src/app/AppController.h
  src/app/AppController.cpp
  src/app/CoverService.h
  src/app/CoverService.cpp
  src/app/GameListModel.h
  src/app/GameListModel.cpp
  src/app/HeroState.h
  src/app/HeroState.cpp
  src/app/SaveWizardController.h
  src/app/SaveWizardController.cpp
  src/app/BackupController.h
  src/app/BackupController.cpp)
option(CHANGYOU_UI_SMOKE "Enable isolated Qt interaction tests and theme captures" OFF)
if(CHANGYOU_UI_SMOKE)
  set_property(SOURCE src/app/main.cpp APPEND PROPERTY COMPILE_DEFINITIONS CHANGYOU_UI_SMOKE)
  find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
  target_link_libraries(changyou PRIVATE Qt6::Test)
  target_sources(changyou PRIVATE tests/app/ThemeSmoke.h tests/app/SessionSmoke.h
                                  tests/app/InteractionSmoke.h tests/app/MotionSmoke.h
                                  tests/app/InteractionCapture.h tests/app/PageSmoke.h
                                  tests/app/ModelSmoke.h)
  set_property(SOURCE src/app/main.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/tests/app")
endif()

qt_add_qml_module(changyou
  URI ChangYou
  VERSION 1.0
  SOURCES src/app/QmlBindings.h
  QML_FILES
    qml/Main.qml
    qml/theme/Theme.qml
    qml/components/GameCard.qml
    qml/components/GameCover.qml
    qml/components/SoftDialog.qml
    qml/components/HintText.qml
    qml/components/DialogNotice.qml
    qml/components/FormScroll.qml
    qml/components/SoftDialogFooter.qml
    qml/components/SoftScrollBar.qml
    qml/components/LibraryGrid.qml
    qml/components/Sidebar.qml
    qml/components/SceneMark.qml
    qml/components/HeroPanel.qml
    qml/components/ContextMenu.qml
    qml/components/AppIcon.qml
    qml/components/RoundedImage.qml
    qml/components/SoftButton.qml
    qml/components/SoftTextField.qml
    qml/components/SoftComboBox.qml
    qml/components/SoftCheckBox.qml
    qml/components/SoftRadioButton.qml
    qml/components/SoftMenuItem.qml
    qml/components/SoftMenu.qml
    qml/components/SoftMenuSeparator.qml
    qml/dialogs/AddGameDialog.qml
    qml/dialogs/PropertiesDialog.qml
    qml/dialogs/RemoveGameDialog.qml
    qml/dialogs/SettingsDialog.qml
    qml/dialogs/SaveWizardDialog.qml
    qml/dialogs/BackupDialog.qml
)
# Artwork and vendored Lucide icons. Keep the list explicit so missing
# final assets fail the configure step instead of shipping a blank UI.
set(CHANGYOU_ART_ASSETS
  assets/images/logo-emblem.png
  assets/images/hero-default.webp
  assets/images/empty-library.webp
  assets/images/default-page.webp
  assets/images/default-page-pink.webp
  assets/images/default-page-blue.webp
  assets/images/cover-fallback-01.webp
  assets/images/cover-fallback-02.webp
  assets/images/cover-fallback-03.webp
  assets/images/cover-fallback-04.webp
  assets/images/cover-fallback-05.webp
  assets/images/cover-fallback-06.webp
  assets/icons/library.svg
  assets/icons/clock.svg
  assets/icons/heart.svg
  assets/icons/plus.svg
  assets/icons/settings.svg
  assets/icons/folder.svg
  assets/icons/folder-open.svg
  assets/icons/save.svg
  assets/icons/rotate-ccw.svg
  assets/icons/x.svg
  assets/icons/minus.svg
  assets/icons/square.svg
  assets/icons/copy.svg
  assets/icons/search.svg
  assets/icons/play.svg
  assets/icons/more-horizontal.svg
  assets/icons/gamepad-2.svg
  assets/icons/external-link.svg
  assets/icons/archive-restore.svg
  assets/icons/trash-2.svg
  assets/icons/LICENSE
  assets/icons/changyou.ico
)
qt_add_resources(changyou "changyou_art"
  PREFIX "/assets"
  BASE "assets"
  FILES ${CHANGYOU_ART_ASSETS}
)

# changyou.rc embeds the only RT_MANIFEST resource (id 1). Without this the
# MSVC linker generates a second default manifest and cvtres fails with
# CVT1100 (duplicate MANIFEST/1).
target_link_options(changyou PRIVATE /MANIFEST:NO)

target_link_libraries(changyou PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Svg Qt6::Concurrent Qt6::Gui)
target_link_libraries(changyou PRIVATE changyou_core)
target_include_directories(changyou PRIVATE src/app)
# Icon extraction uses the Win32 icon/shell APIs. dwmapi supplies the native
# drop shadow / corner preference for the frameless window.
target_link_libraries(changyou PRIVATE user32 gdi32 shell32 dwmapi)

enable_testing()
# Prefer the local source tree populated by scripts/fetch-googletest.ps1,
# so configure works when GitHub is unreachable.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/googletest-src/CMakeLists.txt")
  add_subdirectory(third_party/googletest-src)
else()
  include(FetchContent)
  FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
endif()

add_executable(TestGame tests/helper/TestGame.cpp)
set_target_properties(TestGame PROPERTIES WIN32_EXECUTABLE FALSE)

# Explicit local target, never part of CI, CTest or the portable package.
add_executable(save_stress EXCLUDE_FROM_ALL tests/perf/save_stress.cpp)
target_link_libraries(save_stress PRIVATE changyou_core psapi)

add_executable(core_tests
  tests/core/test_smoke.cpp
  tests/core/test_path_utils.cpp
  tests/core/test_logger.cpp
  tests/core/test_library_store.cpp
  tests/core/test_settings_store.cpp
  tests/core/test_game_library.cpp
  tests/core/test_exe_scanner.cpp
  tests/core/test_process_launcher.cpp
  tests/core/test_save_locator.cpp
  tests/core/test_save_snapshot.cpp
  tests/core/test_save_pipeline.cpp
  tests/core/test_backup_service.cpp
  tests/app/test_hero_state.cpp
  src/app/HeroState.cpp)
target_include_directories(core_tests PRIVATE tests)
target_link_libraries(core_tests PRIVATE GTest::gtest_main changyou_core)
include(GoogleTest)
gtest_discover_tests(core_tests
  PROPERTIES ENVIRONMENT "TEST_GAME_PATH=$<TARGET_FILE:TestGame>")
add_dependencies(core_tests TestGame)

add_test(NAME Packaging.PortableRoot
  COMMAND powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass
    -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/test-portable.ps1")
add_test(NAME Acceptance.SaveObservations
  COMMAND powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass
    -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/test-save-observations.ps1")
set_tests_properties(Packaging.PortableRoot Acceptance.SaveObservations PROPERTIES TIMEOUT 40)

if(CHANGYOU_UI_SMOKE)
  add_dependencies(changyou TestGame)
  add_test(NAME Interaction.Library COMMAND changyou --library-smoke)
  add_test(NAME Interaction.SaveWizard COMMAND changyou --discovery-smoke)
  add_test(NAME Model.ImageCacheAndSorting COMMAND changyou --model-smoke)
  add_test(NAME Interaction.CompactPages COMMAND changyou --compact-smoke)
  add_test(NAME Interaction.Pages COMMAND changyou --pages-smoke)
  add_test(NAME Interaction.HeroPreview COMMAND changyou --hero-smoke)
  add_test(NAME Interaction.Navigation COMMAND changyou --navigation-smoke)
  add_test(NAME Interaction.Sidebar COMMAND changyou --sidebar-smoke)
  add_test(NAME Interaction.ThemeTransition COMMAND changyou --theme-smoke)
  set_tests_properties(Model.ImageCacheAndSorting Interaction.CompactPages Interaction.Library Interaction.SaveWizard Interaction.Pages Interaction.HeroPreview
    Interaction.Navigation Interaction.Sidebar Interaction.ThemeTransition PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_SCALE_FACTOR=1.25"
    TIMEOUT 100)
  add_test(NAME Session.WizardLaunchBackupAndDedupe COMMAND changyou --session-smoke)
  add_test(NAME Session.RollbackAndLocks COMMAND changyou --rollback-smoke)
  add_test(NAME Session.BackupListing COMMAND changyou --listing-smoke)
  add_test(NAME Session.ConcurrentExitQueue COMMAND changyou --queue-smoke)
  set_tests_properties(Session.WizardLaunchBackupAndDedupe Session.RollbackAndLocks
    Session.BackupListing Session.ConcurrentExitQueue PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 160)
endif()
