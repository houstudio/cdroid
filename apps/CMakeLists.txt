SUBDIRLIST(APPDIRS ${CMAKE_CURRENT_SOURCE_DIR})
message("APPDIRS=${APPDIRS}")

IF(BUILD_EXAMPLES)
   ADD_SUBDIRECTORY(samples)
ENDIF(BUILD_EXAMPLES)

IF(BUILD_APPS)
   # On Android only whitelisted product apps build (as payload .so for the
   # NativeActivity host); the rest of the board is desktop-oriented.
   IF(CMAKE_SYSTEM_NAME STREQUAL "Android")
      SET(ANDROID_APPS deskclock)
   ENDIF()
   FOREACH(app ${APPDIRS})
      IF(NOT ${app} STREQUAL "samples")
        IF(CMAKE_SYSTEM_NAME STREQUAL "Android" AND NOT app IN_LIST ANDROID_APPS)
          CONTINUE()
        ENDIF()
        ADD_SUBDIRECTORY(${app})
      ENDIF()
   ENDFOREACH()
ENDIF(BUILD_APPS)
