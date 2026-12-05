# Pointer-Setter Ownership Survey (2026-10-16)

**Status: statistics-first document (user directive) — remediation deferred to a dedicated session.**
Scope: every setter in `src/gui` that STORES a raw pointer member (no GC — each must have a defined
borrow/takeover contract). Method: declaration census by pointed type → per-type dominant contract →
counterexamples within each type. Anchor rule: **whoever's destructor deletes the installed value
declares takeover** — then the setter must free the replaced value on swap and callers must not
reuse/free the handed pointer; if the dtor does not delete, the contract is borrowed and nothing frees.

## 1. Census (88 pointed types / 354 declarations)

Tiers: 🟥 ≥10 decls · 🟧 3–9 · 🟨 2 · ⬜ 1. (widgetEx/minikin/cairomm excluded from the census;
widgetEx gets its own sweep pass. `LmaNodeGE1` rows are regex noise — layout solver internals, not setters.)

| Tier | Types (decls) |
|---|---|
| 🟥 8 types / 174 decls (49%) | Drawable(91) · View(62) · Context(14) · void-misc(12) · CardViewDelegate(12) · Adapter(12) · Transition(11) · Typeface(10) |
| 🟧 9 / 38 (11%) | ViewGroup(9) · CharSequence(7) · Animation(4) · Window(4) · ObjectAnimator(4) · ActivityTransition(4) · Spannable(4) · WindowCallback(3) · NavGraph(3) |
| 🟨 21 / 42 (12%) | ContextMenuInfo · LayoutParams · Bundle · Intent · Menu · KeyListener · TransformationMethod · Toolbar · ValueAnimator · PreferenceDataStore · PropertyChangedListener · Fragment · Scene · PathMotion · EpicenterCallback · … |
| ⬜ 50 / 50 (14%) | MenuItem · TouchDelegate · AccessibilityDelegate · PointerIcon · Handler · ClipData · Cursor · Tokenizer · Validator · MovementMethod · Interpolator · … full list in census table below |

Top families inside the big two: setIcon×10+setBackgroundDrawable×7+setLogo×5+setNavigationIcon
(Drawable); setAnchorView×6+setCustomView×6+setView×5+setContentView (View); setAdapter×12 (Adapter).

## 2. Per-type dominant contract + counterexamples (adjudicated so far)

| Type | Dominant contract | Counterexamples / notes |
|---|---|---|
| **Adapter** | 🟡 borrowed (caller owns) — AdapterView family dtors never delete; addViewInner non-consumptive since 448e7e7bf | none in the setter face. Internal wrapper family (ListView/HeaderViewListAdapter 3dd4fecc3, Spinner DropDownAdapter b7e89b96c) is framework-owns-its-own-wrap, not a setter input — not a counterexample. |
| **CharSequence** (setText) | 🔵 transfer (setText takes ownership; TransformationMethod::getTransformation returns an owned wrapper) | none known. Lifetime rule of record: text outlives DynamicLayout; ~TextView deletes layouts before text. |
| **Spannable** (Selection/watchers) | 🟡 borrowed via NoCopySpan (container never frees/clones) | none. |
| **Validator / Tokenizer** (ACTV/MACTV) | 🟡 borrowed (caller owns; matches AOSP GC) | none. |
| **Drawable** | ⚠️ **split — no single dominant yet** | three mutually-inverse precedents: setTickMark borrowed (788497b87) vs setThumbDrawable/setTrackDrawable takeover (c1519ecb7) vs preference icons pure takeover (de81f6a3c, supersedes flag-split ee81bc5dc). setCompoundDrawables takeover (slot-owned; campaign-adjudicated). Remaining ~80 decls pending the sweep. |
| **View** | pending sweep (62 decls) | known split: Toast::setView is state-split (not-showing: owned-in, freeable by caller; showing: window owns) — W3-3; PopupWindow ⑤ mOwnsContentView split. |
| **Transition / Typeface / rest** | pending sweep | Typeface: known hazard — cached-singleton feeders (family sharing); a takeover misread is an instant double-delete. |
| Context / CardViewDelegate / WindowCallback etc. | borrowed-by-nature (long-lived hosts) — sweep to confirm no dtor deletes | — |

## 3. Sweep results (36 agents / 5 dimensions / adversarial verify; tree at de81f6a3c..625697c7c)

**Totals: 123 setter contracts classified — 83 consistent (OK) + 40 real cases:**

| Category | Count | Meaning |
|---|---|---|
| 1 · takeover-without-swap-free | **14** | leak on every re-set |
| 2 · borrowed-but-freed | **2** | double-free risk (**1 armed TODAY in an app**) |
| 3 · model split | **9** | UAF-capable via AOSP-legal sequences |
| LATENT-UAF | **15** | guardless `delete x; x = arg;` under a dtor delete — no live feeder today |

### 🔴 Category 2 — double-free risk (fix first)
- **ViewPager2::setPageTransformer** (viewpager2.cc:565) — saves RV's owned ItemAnimator raw, RV deletes
  it via setItemAnimator(nullptr); the :574 restore re-installs a freed pointer RV later uses AND deletes
  again. **ARMED: sat63069/page_voice_assistant.cc:2742 feeds it today.**
  **USER-ADJUDICATED CONTRACT (2026-10-16): PageTransformer = CALLER-OWNED, ViewPager1/2 setters BORROW.**
  AOSP calibration: the framework-internal ViewPager (:609-619) is a plain field store with ZERO
  ItemAnimator interaction; androidx ViewPager2 likewise only stores mPageTransformer.
  **In-tree reference implementation: the classic widget/ViewPager (viewpager.cc:424-427) is already
  the correct borrowed shape — plain field store, dtor never touches mPageTransformer.** Fix direction:
  align ViewPager2 to the same store-only shape (no dtor delete) AND drop the ItemAnimator
  save→RV-free→restore dance entirely — it is port-invented code with a broken ownership handshake
  (if the visual need is real, transfer the old animator's ownership OUT of RV before nulling
  instead of letting RV free it).
- hwui::PropertyValuesAnimatorSet::addPropertyAnimator (AVD RT path) — latent, dead code today.

### 🟠 Category 1 — takeover that never frees the replaced value (14)
View::setForeground (view.cc:5699; per-bind free in NavigationMenuPresenter leaks it) · View::setDefaultFocusHighlight ·
ViewGroup::setLayoutTransition · TabWidget::setLeft/RightStripDrawable (tabwidget.cc:160/173; leaks on the
ported CTS sequence itself, tabwidget_cts_tests.cc:294→300) · ListView::setOverscrollHeader/Footer (:2722/:2733) ·
SlidingPaneLayout::setShadowDrawableLeft/Right (:878/:882) · LayerDrawable::setDrawable(int,Drawable*)
(layerdrawable.cc:572, ChildDrawable dtor deletes — **live**) · LayoutTransition::setAnimator(int,Animator*) ·
GridLayoutManager::setSpanSizeLookup · CoordinatorLayout::setStatusBarBackground · FragmentManager::setFragmentFactory.

### 🟠 Category 3 — model splits, UAF-capable (9)
The Toolbar cluster (5): Toolbar::setCollapseIcon (restores a default the takeover ImageView already freed —
**live UAF on the AOSP-legal sequence**) · ToolbarWidgetWrapper::setIcon/setLogo (updateToolbarLogo's
`mLogo?:mIcon` fallback re-feeds a deleted pointer) · ::setNavigationIcon/setDefaultNavigationIcon (raw
mDefaultNavigationIcon branch re-feed) · ActionMenuPresenter::setOverflowIcon.
Menu cluster (2): MenuBuilder::setHeaderIconInt/setHeaderInternal · ActionMenuItem::setIcon (overload split).
Others: CoordinatorLayout::LayoutParams::setBehavior · hwui::PropertyValuesAnimatorSet::setInterpolator (dead code).

### 🟡 LATENT-UAF — guardless-delete idiom, zero live feeders today (15)
AbsSeekBar::setThumb · AbsListView::setSelector (+unconditional null deref) · NumberPicker::setDivider/
setSelectionDivider · KeyboardView::setKeyboard (+immediate getKeys deref) · TextView::setTextCursorDrawable ·
DrawerLayout::setDrawerShadow (per-edge, cross-gravity dtor double-free) + ::setStatusBarBackground ·
ScrollBarDrawable ×4 (guard tests `member != nullptr` instead of `member != arg`) ·
RecyclerView::setLayoutManager [deprecated raw overload] · TabLayout::setSelectedTabIndicator ·
Fragment::setArguments · View::setTouchDelegate · ViewOverlay::remove (BadgeUtils::detachBadgeDrawable glue) ·
PreferenceViewHolder::resetState (re-installs snapshotted mBackground).
**Recommended uniform fix idiom** (already in-tree at ProgressBar/LinearLayout):
`if (member != arg) { hygiene(); delete member; } member = arg;`

### Adjudicated: background vs foreground — the deliberate split (user-reviewed 2026-10-16)

AOSP under GC has no ownership, but its USAGE patterns fork: backgrounds are
one-view-one-drawable install-and-forget (every menu presenter's newDrawable()
clones), while foregrounds carry a detach-and-reuse pattern (BadgeUtils
attach/detach). The port lands each faithfully:
- **View::setBackground = full takeover** (identity guard + hygiene + swap-free
  :5570 + dtor :897). All clone-per-bind feeders (NavigationMenuPresenter
  background, IconMenuPresenter :44/:71, wear icon clones) are leak-free BY
  this contract — install-and-forget just works.
- **View::setForeground = borrowed install + death-transfer dtor** (Toast
  setView shape). Detach-via-null survives (badge reuse); clone installers
  free their own displaced clone at displacement (NavigationMenuPresenter
  fixed, b011ef6e5).
  **USER ADJUDICATION (2026-10-16): the foreground FAMILY is uniformly
  BORROWED - install never frees (badge detach-reuse is the load-bearing
  pattern), and the dtor keeps the death-transfer form (option A: the
  installed drawable is freed with the view; the alternative of not freeing
  at death would re-leak the presenter clones whose views die first, while
  the badge-still-attached-at-host-death edge has zero feeders). Family
  audit: View::setForeground, BoxInsetLayout pass-through+alias, NMP
  setItemForeground (template storage) - all already conform; zero code
  change.**
  **The displacer-frees rule (user, same session): under a borrowed setter,
  when a caller REPLACES a foreground whose displaced drawable has no other
  owner (an install-forget clone), THE DISPLACING CALLER deletes the old one
  - otherwise it leaks. If the displaced drawable is still owned elsewhere
  (the badge pattern), the displacer frees nothing. Discriminator: sole
  ownership of the displaced value. Shape of record: NavigationMenuPresenter
  (b011ef6e5) frees its own previous per-bind clone at displacement.**
Unifying either direction is contraindicated by evidence: unify-borrowed
defends a pattern with zero feeders (background detach-reuse does not exist);
unify-takeover kills the live badge pattern. The split mirrors real AOSP usage.

### Per-type dominant contracts (census types now adjudicated)


- **Drawable**: takeover is the dominant shape among the audited majors (ProgressBar/Switch/CompoundButton/
  ImageView/TextView-compound/LinearLayout-divider/ViewPager-margin textbook-guarded), **borrowed carve-outs
  by design**: AbsSeekBar::setTickMark; leaks cluster in the bare-assign stragglers above.
- **View**: mixed by design — Toast setView state-split, PopupWindow mOwnsContentView split (both documented);
  setContentView-family borrowed (window-owned decor lifecycle).
- **Adapter**: uniformly borrowed across all 10 setAdapter decls (+ framework-owned internal wraps documented).
- **Animator/Transition/LayoutTransition/Interpolator**: takeover-ish with stragglers (setAnimator leak,
  setInterpolator dead-code split).
- **TouchDelegate / Behavior / SpanSizeLookup / FragmentFactory / PageTransformer**: takeover stragglers or
  splits as listed.
- Foundation verified: Resources::getDrawable/TypedArray::getDrawable always return a FRESH owned instance
  (ConstantState cache → newDrawable clone), so every resId-based takeover store is sound.

*Caveat: 4 of the adversarial-verify agents ran during a classifier outage (LayoutTransition.setAnimator,
LayerDrawable.setDrawable, Fragment.setArguments, TabWidget.setRightStripDrawable) — their confirmations were
spot-checked by the orchestrator but deserve a second read at remediation time.*

## 4. Fix-order policy (for the remediation session)

1. Per type, first crown the dominant contract (majority + AOSP fidelity), then fix counterexamples
   TOWARD it — no one-size-fits-all across types.
2. Category order: 2 (double-free risk) > LATENT-UAF (live crash risk) > 1 (leak) > 3 (split).
3. Every takeover conversion must sweep existing feeders first (stack/shared/same-pointer feeds) —
   the W3-3 lesson; broad battery + perturb + per-suite vg gate after.
4. Self-assignment guard (`if (new == stored) return;`) is mandatory on any takeover setter that can
   receive a pointer it already owns — AbsSeekBar BLOCKER precedent, three same-family incidents to date
   (Toast setView · setTickMark · preference setIcon).

## 5. Related records

- vg soak: /tmp/rev1c-vgsoak (362-suite queue, results.csv + logs/; truth summarizer truth.py).
- Adjudication commits referenced: 448e7e7bf (addView non-consumptive) · b7e89b96c (Spinner wrapper) ·
  3dd4fecc3 (ListView wrapper identity) · 788497b87 (tickMark borrowed) · c1519ecb7 (Switch takeover) ·
  ee81bc5dc→de81f6a3c (preference icons takeover) · W3-3 bb9c8f685 chain (AbsSavedState super chain).
- App-pitfalls skill: `apps/skills/cdroid-app-pitfalls.md` §1 (the caller-facing contract table — update it
  when counterexamples get remediated).
