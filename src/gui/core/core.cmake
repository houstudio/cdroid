SET(CORE_SOURCES
    core/app.cc
    core/attributeset.cc
    core/context.cc         # cdroid::Context AOSP ID-based resource getters (defaults)
    core/environment.cc     # android.os.Environment port (data/storage roots)
    #core/basebundle.cc
    #core/bundle.cc
    core/transform.cc
    core/calendar.cc
    core/timezone.cc      # java.util.TimeZone port (CDTZ tzdata blob; see scripts/tzbuilder.py)
    core/simpletimezone.cc # java.util.SimpleTimeZone port (annual-rule DST zones, ojluni)
    core/gregoriancalendar.cc
    core/chinesecalendar.cc
    core/ethiopiccalendar.cc
    core/copticcalendar.cc
    core/cecalendar.cc
    core/buddhistcalendar.cc
    core/dangicalendar.cc
    core/persiancalendar.cc
    core/islamiccalendar.cc
    core/japanesecalendar.cc
    core/taiwancalendar.cc
    core/indiancalendar.cc
    core/hebrewcalendar.cc
    core/canvas.cc
    core/color.cc
    core/display.cc
    core/displaymetrics.cc
    core/epollwrapper.cc
    core/englishinputmethod.cc
    core/graphdevice.cc
    core/googlepinyin.cc
    core/handler.cc
    core/handlerthread.cc   # android.os.HandlerThread
    core/inputdevice.cc
    #core/virtualinputdevice.cc
    core/inputeventsource.cc
    core/koreaninputmethod.cc
    core/japanesekana.cc
    core/japaneseromaji.cc
    core/inputmethod.cc
    core/imeselectioncontroller.cc
    core/inputmethodmanager.cc
    core/insets.cc
    content/intent.cc
    core/activityfactory.cc
    core/uri.cc
    core/iostreams.cc
    core/keyboard.cc
    core/keycharactermap.cc
    core/keylayoutmap.cc
    #core/layout.cc
    core/looper.cc
    core/cachetrimregistry.cc   # CacheTrimRegistry/CacheRegistry: memlimiter P2 (unwired)
    core/memorytag.cc           # MemoryTag accounting: memlimiter P0 (unwired)
    core/budgetwatch.cc         # BudgetWatch pressure loop: memlimiter P1 (the --mem-budget/--trim-level/--mem-report CLI face)
    core/message.cc
    core/messagequeue.cc
    core/parcel.cc
    core/path.cc
    core/pathmeasure.cc
    core/outline.cc
    core/porterduff.cc
    core/preferences.cc
    core/process.cc
    core/queuedwork.cc       # android.app.QueuedWork (core placement: generic infra)
    core/countdowntimer.cc
    core/systemclock.cc
    core/tokenizer.cc
    core/xmlpullparser.cc
    core/typeface.cc
    core/fontvariationaxis.cc # android.graphics.fonts.FontVariationAxis
    core/fontlistparser.cc
    #core/uieventsource.cc
    core/virtualkeymap.cc
    core/windowmanager.cc
)

list(APPEND CORE_SOURCES
    core/wifimanager.cc
    core/wifissid.cc
)

if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    message("Building on Windows with MSVC compiler")
    list(APPEND CDROID_SOURCES core/wepoll.cc)
endif()

