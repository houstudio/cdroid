# **V5.8.8**
  - RecyclerView: androidx alignment sweep (helpers, snap, GapWorker, ItemTouchHelper, SGLM) + crash fixes
  - RecyclerView: DiffUtil / SortedList / ConcatAdapter / AsyncListDiffer / AsyncListUtil ports
  - ARTEMIS external-agent loop end to end: in-process accessibility helper (--artemis-helper,
    protocol v2 /ping /snapshot /action, multi-window trees) + the app-independent argv pair
    (screencap / input, uinput injection) + adb-facing shims (settings/svc/wm/dumpsys/getprop,
    APK-only pm install); --no-ime for agent runs
  - input stack: uinput v5 UI_ABS_SETUP path restored (uninitialized absinfo was the erratic
    EINVAL); hot-plug reader is zero-sleep now (tick-driven pending opens, IN_ATTRIB wake);
    X11-free uinput direct path with linger-safe tail events
  - binary AXML resources end to end (aapt2 AXML + resources.arsc + 9-patch chunks in pak, R.h from real arsc ids)
  - AttributeSet and attributes on int resource ids; TypedArray/TypedValue aligned with AOSP
  - build-time resource overlay; multi-pak 0x7f id pinning; i18n.dat packed into pak
  - new TextView with spannable rich text; StaticLayout/DynamicLayout/BoringLayout on minikin
  - fonts.xml + R.font replace fontconfig matching; emoji editing/display parity; CBDT color emoji
  - android.transition; androidx.navigation; Fragment/FragmentManager back stack
  - ConstraintLayout/MotionLayout complete; FlexboxLayout; Material default styles for design widgets
  - AlarmManager (suspend-aware BOOTTIME timerfds on the main looper) + in-process PendingIntent
  - in-process accessibility service; UiAutomation test drivers (--auto-test / --test-script)
  - AOSP Music facade app; preferencedemo settings chrome, transitions, AUTOCYCLE driver
  - valgrind campaigns: teardown/UAF/leak fixes, drawable audit vs AOSP, window ghost sweep
  - tests: Looper, coretests text/i18n, key navigation, CTS (KeyListener/drawable/os); gui_test pure/visual modes
# **4.9.6
  - some memleaks
  - add TouchDevice VirtualKeyMap support
  - fix NumberPicker::onTouchEvent's behavior(ACTION_CANCEL)
  - add AChartEngine(Kplot is removed)
# **V4.8.6
  - AnimatedImageDrawable add decodeWorker thread.
  - Fix ColorStateLists's defaultColor
  - add BadgeDrawable
  - Elegant Resource Cleanup and Exit
  - add CardView
  - add RoundRectDrawable,RoundRectDrawableWithShadow
  - Fix GridLayout's layout issues
  - Change RecyclerView::setLayoutManager(LayoutManager*) to setLayoutManager(std::unique_ptr<LayoutManager>)
# **V4.6.9
  - add MotionEvent for MouseDevice support.
  - add Tablayout::setTabIndicatorAnimationMode(tabIndicatorAnimationMode:linear,elastic,fade)
  - add TabLayoutMediator(make TabLayout working friendly with ViewPager2)
  - add single Frame's Webp to Bitmapdrawable supported
  - add Bitmap,Jpeg2000 support
  - fix HorizontalScrollView's fling.
  - fix RippleDrawable's memleak
# **V4.4.8
  - DrawerLayout add Top/Bottom slider,friendly for landscape and portrait
  - Add XCB Graph support,faster than XLIB and less tearing
  - Add AsyncInflater
  - Add SlidingPaneLayout
  - Fix TabLayout's double free & memleak issues
  - Fix ViewDragHelper's memleak
  - TextView's fontstyle add Italic support
  - Fix NumberPicker's divider position in horizontal mode
  - Remove InputDevice::popEvent,Add InputDevice::drainEvents
# **V4.3.3
  - Toolbar
  - GestureOverlayView OK.
  - fix TextView::getBaseline
  - fix GridLayout::LayoutParams's layout_gravity
  - add BaseBundle,Bundle
  - add BitmapDrawable::isStateful
  - add DynamicAnimation,SpringAnimation,FlingAnimation
  - add porting/android
  - fix Spinner,try it now:)
  - fix ViewPage2
  - fix Assets's parser
  - fix ViewOverlay's memleaks
  - fix ViewPager's crash issue while Adapter.getItemPosition return NONE
# **V3.8.6
  - XmlPullParser is more compatible with android.
  - Resource parser changed to xmlpullparser,more faster versions.
  - Bug fixes
# **V3.8.0
  - Add VectorDrawable
  - Add AnimatedVectorDrawable
  - Add AnimationScaleListDrawable
  - Add XmlPullParser
  - Add DrawableInflater
  - Fix LayoutDirection's inherite
  - AnimatedStateListDrawable working
  - Change all drawables's parser to XmlPullPaser,drawables'inflate is more strong than ever
  - Fix WindowManager::sendToBack
  - Other's bug fixes"
# **V3.6.0
  - Add SoundPool,Environment
  - Fix AnimatorSet,ObjectAnimator's memleak
  - Fix some Recyclerview's memleak
  - Fix RotateDrawable AnimatedRotateDrawable's invalidate issues
  - Fix Globale Properties's memleak(make valgrind happy)
  - Fix DefaultItemAnimator's memleak
  - Fix StateListAnimator's memleak
  - Fix Switch's memleak caused by thumb's animator
  - RecyclerView add GapWorker support(with prefetch support features)

# **V3.4.5
  - AnimatorInflater
  - AnimatorSet,PropertyValueHolder OK.
  - GradientDrawable add pattern(image surface)gradient.
  - Add StateListAnimator support.
  - Fix ScrollView.onOverScrolled
  - Fix several Invalidate Issues
  - Fix RecyclerView's dragdrop issues
  - ViewPager2
  - FastScroll add animator support
  - Add Accessibility api entries
  - Some Bug fixes
# **V3.0.0
  - add CoordniatorLayout
  - add Win32 porting
  - add some losting fucntions
  - add allwinner tina's porting
# **V2.1.0**
  - Some bug fix.
  - add CMS(Color Manager System).
  - Cairo::Pattern add dither support.
  - Apng animation supported reopened(with less memory).
  - BitmapDrawable,GradientDrawable add Dither support,GradientDrawable with alpha optimized.
  - RecyclerView can working on lower(default) poolsize.
  - add new image-decoders,all image is decoded to RGBA32. ui layer compsition can be faster than ever.
  - add GestureDetector

# **V2.0.66**
  - Some bug fixes
  - RecyclerView's ItemAnimator and ItemTouchHelper is supported
  - Animation's Callback has moved to Choregrapher
  - Add HandlerActionQueue,View's Runnable can be post/removes while view it not attached.

# **V2.0.0**
  - The first stable public version.
  - fix many small memleak
  - ColorStateList is designed to no freed(managed by map)
  - Each interpolater is designed to be has a global intstance,and io free is needed;other customer instance is owned by caller

# **V1.0.0**
  - Commemorating the Miniwin versions, do not use for commercial purposes. 

