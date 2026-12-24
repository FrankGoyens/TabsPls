cmake_minimum_required(VERSION 3.16)

project(LightSpeedFileExplorer LANGUAGES CXX)
include(CPack)

add_subdirectory(../../TabsPls_Core TabsPlsCore)
add_subdirectory(../../TabsPls_Core/TabsPls_Core_StdFileSystem TabsPls_Core_StdFileSystem)

set(CMAKE_INCLUDE_CURRENT_DIR ON)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(WIN32)
  find_package(Qt6 6.5 COMPONENTS Widgets Concurrent REQUIRED)
else()
  find_package(Qt6 COMPONENTS Widgets Concurrent REQUIRED)
endif()

set(TS_FILES LightSpeedFileExplorer_en_GB.ts)

set(LightSpeedFileExplorer_Headers
  FileSystemDefsConversion.hpp
  TabsPlsMainWindow.hpp
  FileListViewModel.hpp
  FileListTableView.hpp
  DirectoryInputField.hpp
  FileListTableViewWithFilter.hpp
  FilterHookedFileListTableView.hpp
  FilterHookedLineEdit.hpp
  CurrentDirectoryFileOpQtImpl.hpp
  FileBrowserWidget.hpp
  FutureWatchDialog.hpp
  QObjectProgressReport.hpp
  QObjectRecycleExceptionHandler.hpp
  FutureWatchDialogWithProgressBar.hpp
  ShowIsReadySignaler.hpp
  AssociatedIconProvider.hpp
  IconRetrievalRunnable.hpp
  FlattenedDirectoryViewModel.hpp
  DirectoryChanger.hpp
  FileEntryModel.hpp
  FileBrowserViewModelSwitcher.hpp
  FileBrowserViewModelProvider.hpp
  FileRetrievalRunnable.hpp
  FileRetrievalByDispatch.hpp
  EscapePodLauncher.hpp
  WindowsNativeContextMenu.hpp
  TabsPlsLogQt.hpp

  toolbars_plugin/PluginProvisionedToolbar.hpp
  toolbars_plugin/MouseWheelClickEventFilter.hpp
)

set(LightSpeedFileExplorer_Sources
  main.cpp
  FileSystemDefsConversion.cpp
  TabsPlsMainWindow.cpp
  FileListViewModel.cpp
  FileListTableView.cpp
  DirectoryInputField.cpp
  FileListTableViewWithFilter.cpp
  FilterHookedFileListTableView.cpp
  FilterHookedLineEdit.cpp
  CurrentDirectoryFileOpQtImpl.cpp
  FileBrowserWidget.cpp
  QObjectProgressReport.cpp
  FutureWatchDialogWithProgressBar.cpp
  ShowIsReadySignaler.cpp
  FutureWatchDialog.cpp
  FlattenedDirectoryViewModel.cpp
  FileEntryModel.cpp
  FileBrowserViewModelSwitcher.cpp
  FileRetrievalRunnable.cpp
  FileRetrievalByDispatch.cpp
  EscapePodLauncher.cpp
  TabsPlsLogQt.cpp

  toolbars_plugin/PluginProvisionedToolbar.cpp
  toolbars_plugin/MouseWheelClickEventFilter.cpp
)

add_executable(LightSpeedFileExplorer  
  ${LightSpeedFileExplorer_Headers}
  ${LightSpeedFileExplorer_Sources}
  
  ${TS_FILES}
)
if(UNIX)
  set_target_properties(LightSpeedFileExplorer PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
endif()

target_link_libraries(LightSpeedFileExplorer PRIVATE TabsPls_Core TabsPls_Core_StdFileSystem)

install(TARGETS LightSpeedFileExplorer)
if(WIN32)
  #This would be provided by the provision_embdeddable_python.py script
  install(DIRECTORY ${CMAKE_BINARY_DIR}/tabspls_embedded_python TYPE BIN)

  install(DIRECTORY ${CMAKE_BINARY_DIR}/$<CONFIG>/ DESTINATION bin FILES_MATCHING PATTERN *.dll)

  set(TABSPLS_PORTABLE_WINDOWS OFF CACHE BOOL "Indicates the intention that the program will be deployed as a portable application. To be used from a thumb drive for instance.")
  if(TABSPLS_PORTABLE_WINDOWS)
    #This would be provided by the provision_embeddable_vcruntime.sh script
    install(DIRECTORY ${CMAKE_BINARY_DIR}/tabspls_embedded_vcruntime/ DESTINATION bin FILES_MATCHING PATTERN *)
    install(FILES ${CMAKE_SOURCE_DIR}/portable_launcher/Launch.bat TYPE BIN)
  endif()
endif()

#Conditionally link agains the Python component
set(FILESYSTEM_DEFS_INCLUDE_PATH ${CMAKE_SOURCE_DIR}/../../TabsPls_Core/TabsPls_Core_StdFileSystem/include)
add_subdirectory(../../TabsPls_Python TabsPls_Python)
set(USE_PYTHON_COMPONENT ON CACHE BOOL "Use Python for more platform independant features, and to have user extension endpoints")
if(Python3_FOUND AND USE_PYTHON_COMPONENT)
  message(STATUS "TabsPls Python component will be used")
  target_link_libraries(LightSpeedFileExplorer PRIVATE TabsPls_Python)
else()
  message(STATUS "TabsPls Python component will NOT be used")

  #Stub the components that would otherwise be implemented by the Python components
  target_sources(LightSpeedFileExplorer PRIVATE Send2Trash_stub.cpp EmbeddedPython_stub.cpp Toolbar_stub.cpp)
  target_include_directories(LightSpeedFileExplorer PRIVATE ../../TabsPls_Python/include)
endif()

if(WIN32)
  set(USE_WINAPI_ICON_PROVIDER ON CACHE BOOL "Use the Windows API to retrieve icons associated with files.")
  if(USE_WINAPI_ICON_PROVIDER)
    message(STATUS "TabsPls Windows API icon provider will be used")
    target_sources(LightSpeedFileExplorer PRIVATE TabsPls_WinIconExtract/AssociatedIconProvider.cpp)

    target_sources(LightSpeedFileExplorer PRIVATE TabsPls_WinIconExtract/WinIconExtract/WinIconExtract.cpp)
    target_include_directories(LightSpeedFileExplorer PRIVATE TabsPls_WinIconExtract/WinIconExtract/include)
    
    #There is a non-portable include path in a Windows-specific header
    if (${CMAKE_CXX_COMPILER_ID} STREQUAL "Clang")
        set_source_files_properties(TabsPls_WinIconExtract/WinIconExtract/WinIconExtract.cpp PROPERTIES COMPILE_FLAGS -Wno-nonportable-include-path)
    endif()

    target_link_libraries(LightSpeedFileExplorer PRIVATE shell32 ole32)
  endif()

  #Provision resource file for icons and such
  set(APP_ICON_RESOURCE_WINDOWS ${CMAKE_SOURCE_DIR}/../../res/boot_icon.ico)
  get_filename_component(APP_ICON_RESOURCE_WINDOWS ${APP_ICON_RESOURCE_WINDOWS} ABSOLUTE)
  configure_file(res_win32/resources.rc.template ${CMAKE_CURRENT_SOURCE_DIR}/res_win32/resources.rc)
  target_sources(LightSpeedFileExplorer PRIVATE res_win32/resources.rc)

  set(USE_WINAPI_CONTEXT_MENU ON CACHE BOOL "Use the Windows API to be able to open a context menu (like the context menu in Windows explorer).")
  if(USE_WINAPI_CONTEXT_MENU) 
    message(STATUS "TabsPls Windows API context menu will be used")
    target_sources(LightSpeedFileExplorer PRIVATE WindowsNativeContextMenu.cpp)
  endif()
endif()

if(NOT USE_WINAPI_ICON_PROVIDER)
  message(STATUS "TabsPls Windows API icon provider will NOT be used")
  target_sources(LightSpeedFileExplorer PRIVATE AssociatedIconProvider_stub.cpp)
endif()

if(NOT USE_WINAPI_CONTEXT_MENU) 
  message(STATUS "TabsPls Windows API context menu will NOT be used")
  target_sources(LightSpeedFileExplorer PRIVATE WindowsNativeContextMenu_Stub.cpp)
endif()


#Link against required Qt component
target_link_libraries(LightSpeedFileExplorer
  PRIVATE Qt6::Widgets Qt6::Concurrent)

if(WIN32)
  qt6_generate_deploy_app_script(
    TARGET LightSpeedFileExplorer
    OUTPUT_SCRIPT deploy_script
    NO_COMPILER_RUNTIME
  )
  install(SCRIPT ${deploy_script})
endif()

#Put the icon file in the build folder
configure_file(../../res/boot_icon_32.png ${CMAKE_CURRENT_BINARY_DIR}/res/boot_icon_32.png COPYONLY)
set(TABSPLS_APP_ICON boot_icon_32.png)
configure_file(res/resources.qrc.template ${CMAKE_CURRENT_BINARY_DIR}/res/resources.qrc)
target_sources(LightSpeedFileExplorer PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/res/resources.qrc)

# Build EscapePod alongside the application.
add_subdirectory(EscapePod)
if(UNIX)
  set_target_properties(EscapePod PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
else()
  add_custom_command(TARGET LightSpeedFileExplorer POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:EscapePod> $<TARGET_FILE_DIR:LightSpeedFileExplorer>
      COMMENT "Copying EscapePod alongside LightSpeedFileExplorer..."
  )
endif()
add_dependencies(LightSpeedFileExplorer EscapePod)

option(TABSPLS_BUILD_QT_TESTS "Build Qt file browser tests" OFF)
if(TABSPLS_BUILD_QT_TESTS)
  find_package(Qt6 COMPONENTS Test REQUIRED)
  enable_testing()

  get_target_property(qt_test_sources LightSpeedFileExplorer SOURCES)
  list(REMOVE_ITEM qt_test_sources main.cpp)
  add_executable(FileBrowserQtTests ${qt_test_sources} tests/FileBrowserQtTests.cpp)
  target_include_directories(FileBrowserQtTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    $<TARGET_PROPERTY:LightSpeedFileExplorer,INCLUDE_DIRECTORIES>)
  target_link_libraries(FileBrowserQtTests PRIVATE
    $<TARGET_PROPERTY:LightSpeedFileExplorer,LINK_LIBRARIES> Qt6::Test)
  if(UNIX)
    set_target_properties(FileBrowserQtTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
  endif()
  add_test(NAME FileBrowserQtTests COMMAND FileBrowserQtTests)
  set_tests_properties(FileBrowserQtTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

  add_executable(FileListViewModelTest
    ../../TabsPls_Test/testFileListViewModel.cpp
    FileListViewModel.hpp FileListViewModel.cpp
    FileEntryModel.cpp FileSystemDefsConversion.cpp
    IconRetrievalRunnable.hpp AssociatedIconProvider_stub.cpp
    FileBrowserViewModelProvider.hpp FileBrowserViewModelSwitcher.cpp
    FlattenedDirectoryViewModel.hpp FlattenedDirectoryViewModel.cpp
    FileRetrievalRunnable.hpp FileRetrievalRunnable.cpp FileRetrievalByDispatch.cpp
  )
  target_include_directories(FileListViewModelTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(FileListViewModelTest PRIVATE
    TabsPls_Core_StdFileSystem Qt6::Widgets Qt6::Concurrent Qt6::Test)
  if(APPLE)
    set_target_properties(FileListViewModelTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
  endif()
  add_test(NAME FileListViewModelTest COMMAND FileListViewModelTest)
  set_tests_properties(FileListViewModelTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(APPLE)
  file(GENERATE OUTPUT "$<TARGET_FILE_DIR:LightSpeedFileExplorer>/qt.conf"
       CONTENT "[Paths]\nPlugins=${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}\n")
endif()
