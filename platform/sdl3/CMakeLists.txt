# Desktop / mobile frontend. SDL3 is found on the system if installed,
# otherwise downloaded and built from source (needs internet on first build).

# iOS always builds SDL from source (a Mac's installed SDL is for macOS).
if(NOT IOS)
  find_package(SDL3 CONFIG QUIET)
endif()
if(NOT SDL3_FOUND)
  if(NOT REQUIEM_FETCH_SDL)
    message(WARNING "SDL3 not found and REQUIEM_FETCH_SDL is OFF: skipping the 'requiem' app target")
    return()
  endif()
  include(FetchContent)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG        ${REQUIEM_SDL3_TAG}
    GIT_SHALLOW    TRUE)
  FetchContent_MakeAvailable(SDL3)
endif()

if(IOS)
  # The app's icon (tools/app_icon.py draws it). As a resource, Xcode compiles
  # the catalog; the target's APPICON_NAME below says which picture is the icon.
  set(_requiem_ios_assets "${CMAKE_CURRENT_SOURCE_DIR}/ios/Assets.xcassets")
  set_source_files_properties("${_requiem_ios_assets}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  add_executable(requiem MACOSX_BUNDLE main.cpp ios/ios_device.mm ios/external_display.mm
                 "${_requiem_ios_assets}")
  target_link_libraries(requiem PRIVATE requiem_core SDL3::SDL3 "-framework UIKit" "-framework Foundation"
                        "-framework UniformTypeIdentifiers")
else()
  add_executable(requiem WIN32 MACOSX_BUNDLE main.cpp)
  target_link_libraries(requiem PRIVATE requiem_core SDL3::SDL3)
endif()
target_compile_definitions(requiem PRIVATE REQUIEM_CONTENT_DIR="${REQUIEM_CONTENT_DIR}")

set_target_properties(requiem PROPERTIES
  MACOSX_BUNDLE_BUNDLE_NAME "Requiem"
  MACOSX_BUNDLE_GUI_IDENTIFIER "local.requiem.engine"
  MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
  XCODE_GENERATE_SCHEME TRUE
  XCODE_SCHEME_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# iPhone and iPad (docs/IOS.md): our Info.plist (file sharing for the
# player's disc image, every orientation, no status bar), signed with the
# team given as REQUIEM_IOS_TEAM (or chosen in Xcode).
if(IOS)
  set(REQUIEM_IOS_TEAM "" CACHE STRING "Apple development team id for signing the iOS app")
  set(REQUIEM_IOS_BUNDLE_ID "local.requiem.engine" CACHE STRING "The iOS app's bundle identifier")
  set_target_properties(requiem PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist.in"
    MACOSX_BUNDLE_GUI_IDENTIFIER "${REQUIEM_IOS_BUNDLE_ID}"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${REQUIEM_IOS_BUNDLE_ID}"
    XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon"
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "17.0"
    XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Automatic"
    XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "${REQUIEM_IOS_TEAM}"
    XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC "YES")
endif()

# Ship content with the executable: inside the .app on Apple platforms, next
# to the executable everywhere else. The app looks there first at runtime.
if(IOS)  # an iOS bundle is flat: content sits beside the executable
  add_custom_command(TARGET requiem POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${REQUIEM_CONTENT_DIR}"
            "$<TARGET_BUNDLE_DIR:requiem>/content")
elseif(APPLE)
  add_custom_command(TARGET requiem POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${REQUIEM_CONTENT_DIR}"
            "$<TARGET_BUNDLE_CONTENT_DIR:requiem>/Resources/content")
else()
  add_custom_command(TARGET requiem POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${REQUIEM_CONTENT_DIR}"
            "$<TARGET_FILE_DIR:requiem>/content")
endif()
