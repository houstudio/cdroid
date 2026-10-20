
include(core/core.cmake)
include(view/view.cmake)
include(animation/animations.cmake)
include(drawable/drawables.cmake)
include(widget/widget.cmake)
include(menu/menu.cmake)
include(transition/transition.cmake)
include(lifecycle/lifecycle.cmake)
include(savedstate/savedstate.cmake)
include(fragment/fragment.cmake)
include(widgetEx/widgetex.cmake)
include(navigation/navigation.cmake)
include(content/content.cmake)
include(preference/preference.cmake)

list(APPEND CDROID_SOURCES
    private/inputeventlabels.cc
    ${CORE_SOURCES}
    ${VIEW_SOURCES}
    ${ANIMATION_SOURCES}
    ${DRAWABLE_SOURCES}
    ${WIDGET_SOURCES}
    ${MENU_SOURCES}
    ${TRANSITION_SOURCES}
    ${LIFECYCLE_SOURCES}
    ${SAVEDSTATE_SOURCES}
    ${FRAGMENT_SOURCES}
    ${WIDGETEX_SOURCES}
    ${WEAR_SOURCES}
    ${NAVIGATION_SOURCES}
    ${CONTENT_SOURCES}
    ${PREFERENCE_SOURCES}
)

# android.app services not tied to the dialog feature set
list(APPEND CDROID_SOURCES
    app/alarmmanager.cc
    app/pendingintent.cc
)

if(ENABLE_AUDIO)
    list(APPEND CDROID_SOURCES
        media/audiomanager.cc
        media/soundpool.cc
        media/audiorecord.cc
        )
endif()

if(ENABLE_GESTURE)
    list(APPEND CDROID_SOURCES
        gesture/gesture.cc
        gesture/gesturelibraries.cc
        gesture/gestureoverlayview.cc
        gesture/gesturestore.cc
        gesture/gesturestroke.cc
        gesture/gestureutils.cc
        gesture/instance.cc
        gesture/instancelearner.cc
        gesture/learner.cc
        gesture/orientedboundingbox.cc
    )
endif(ENABLE_GESTURE)

if(ENABLE_DIALOGS OR ENABLE_SPINNER)
    list(APPEND CDROID_SOURCES
        app/alertcontroller.cc
        app/alertdialog.cc
        app/alertdialoglayout.cc   # com.android.internal.widget.AlertDialogLayout
        app/buttonbarlayout.cc     # com.android.internal.widget.ButtonBarLayout
        app/dialog.cc
        app/datepickerdialog.cc
        app/uiautomation.cc
        app/autotest.cc
        app/artemishelper.cc
        app/dialogtitle.cc         # com.android.internal.widget.DialogTitle
        app/progressdialog.cc
        app/searchableinfo.cc     # android.app.SearchableInfo stub consumed by SearchView
    )
endif(ENABLE_DIALOGS)

