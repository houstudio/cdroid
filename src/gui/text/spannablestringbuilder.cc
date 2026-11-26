#include <text/spannablestringbuilder.h>
#include <text/String.h>
#include <text/inputfilter.h>
#include <text/textwatcher.h>
#include <porting/cdlog.h>
#include <algorithm>
#include <unordered_set>
namespace cdroid{
// Mutable SpannableStringBuilder: builder-style mutable spannable (similar to Android's SpannableStringBuilder)
SpannableStringBuilder::SpannableStringBuilder(const std::u16string& text)
        : SpannableStringInternal(text){
}

SpannableStringBuilder::SpannableStringBuilder(const CharSequence*text)
    :SpannableStringInternal(text,0,text?(int)text->length():0,false){
}

SpannableStringBuilder::SpannableStringBuilder(const CharSequence*source, int start, int end)
    :SpannableStringInternal(source,start,end,false){
}

std::vector<const ParcelableSpan*> SpannableStringBuilder::getSpans(
        int queryStart, int queryEnd, const SpanFilter& kind,
        bool sortByInsertionOrder) const {
    /* AOSP SpannableStringBuilder.getSpans(queryStart, queryEnd, kind,
       sortByInsertionOrder) (@hide). sort=true is exactly the public 3-arg
       result (heap sort by priority DESC, insertion ASC — the inherited
       stable hoist over insertion-ordered storage gives the same total
       order), so delegate. sort=false skips the heap sort and returns the
       interval-tree walk order: AOSP keeps its span ARRAY sorted by start
       (restoreInvariants invariant 1 — a stable insertion sort, so equal
       starts keep insertion order) and the in-order tree walk visits it
       ascending while hoisting each priority span ahead of the first
       strictly-lower priority collected so far. The flat vector reproduces
       that observationally: collect the matches (vector order = insertion
       order), stable-sort by start, then run the same hoist as the 3-arg
       path. */
    if (sortByInsertionOrder) {
        return SpannableStringInternal::getSpans(queryStart, queryEnd, kind);
    }

    struct Match {
        const ParcelableSpan* span;
        int start;
        int priority;
    };
    std::vector<Match> matches;
    for (const auto& r : mSpans) {
        if (r.start > queryEnd || r.end < queryStart) {
            continue;
        }
        if (r.start != r.end && queryStart != queryEnd) {
            if (r.start == queryEnd || r.end == queryStart) {
                continue;
            }
        }
        if (!kind.test(r.span)) {
            continue;
        }
        matches.push_back({r.span, r.start, (int)(r.flags & Spanned::SPAN_PRIORITY)});
    }

    // Stable by start; vector order is insertion order, so equal starts keep
    // insertion order (AOSP's stable insertion sort invariant).
    std::stable_sort(matches.begin(), matches.end(),
                     [](const Match& a, const Match& b) { return a.start < b.start; });

    std::vector<const ParcelableSpan*> result;
    result.reserve(matches.size());
    /* Parallel priority array (stack-SBO): getSpanFlags() is an O(n) reverse
     * scan — one per comparison made the hoist quadratic. */
    int prioStack[16];
    std::vector<int> prioHeap;
    bool prioOnStack = true;
    for (const auto& m : matches) {
        // Priority spans jump ahead of the first strictly-lower priority;
        // zero-priority (and equal-priority) spans append — stable hoist.
        if (prioOnStack && result.size() >= 16) {
            prioHeap.assign(prioStack, prioStack + result.size());
            prioOnStack = false;
        }
        const int* prio = prioOnStack ? prioStack : prioHeap.data();
        size_t d = 0;
        while (d < result.size() && m.priority <= prio[d]) d++;
        if (prioOnStack) {
            for (size_t j = result.size(); j > d; j--) prioStack[j] = prioStack[j - 1];
            prioStack[d] = m.priority;
        } else {
            prioHeap.insert(prioHeap.begin() + d, m.priority);
        }
        result.insert(result.begin() + d, m.span);
    }
    return result;
}

void SpannableStringBuilder::setSpan(const ParcelableSpan* what, int start, int end, int flags) {
    if (!what) return;
    /* AOSP SpannableStringBuilder.setSpan -> checkRange("setSpan", start, end)
     * (:686, SpannableStringInternal.checkRange:482-505): out-of-range span
     * bounds THROW IndexOutOfBoundsException - the old port-side clamping
     * silently accepted them, which is exactly what the CTS
     * setSelection(-1) arms catch (EditText.setSelection delegates to
     * Selection -> setSpan on the Editable). */
    const int len = (int)mText.length();
    if (end < start) {
        throw std::out_of_range("setSpan has end before start");
    }
    if (start > len || end > len) {
        throw std::out_of_range("setSpan ends beyond length " + std::to_string(len));
    }
    if (start < 0 || end < 0) {
        throw std::out_of_range("setSpan starts before 0");
    }
    // Android allows zero-length (point) spans — selection cursors rely on them.
    // Update in place if the span is already present (Android does this); this
    // also prevents a duplicate owned pointer that would double-free on destroy.
    for (auto& r : mSpans) {
        if (r.span == what) {
            sendSpanChanged(what, r.start, r.end, start, end);
            r.start = start;
            r.end = end;
            r.flags = flags;
            return;
        }
    }
    addSpan(what, start, end, flags);
    // Fire SpanWatcher.onSpanAdded — Android's SpannableStringBuilder.setSpan does
    // this for a newly-inserted span. Without it the host TextView::spanChange is
    // never notified of the FIRST selection (markers are added fresh), so the
    // selection highlight never appears until a later in-place update.
    sendSpanAdded(what, start, end);
}

void SpannableStringBuilder::removeSpan(const ParcelableSpan* what) {
    // AOSP: removeSpan(what) == removeSpan(what, 0) — always notify.
    removeSpan(what, 0);
}

void SpannableStringBuilder::removeSpan(const ParcelableSpan* what, int flags) {
    // AOSP removeSpan(i, flags) (SSB.java:478-503): the span record is removed
    // and invariants restored BEFORE sendSpanRemoved fires, so watchers observe
    // getSpanStart/End(what) == -1 and getSpanFlags(what) == 0 inside the
    // callback (Selection.removeSelection relies on this to deliver
    // onSelectionChanged(-1, -1)). The object free (disposeSpan) stays after
    // the notification: Java keeps the span alive for watchers via GC.
    // A removal carrying SPAN_INTERMEDIATE detaches silently while the record
    // disposal itself always happens. Loop covers legacy duplicate records.
    std::vector<SpanRecord> removedRecords;
    for (auto it = mSpans.begin(); it != mSpans.end();) {
        if (it->span == what) {
            removedRecords.push_back(*it);
            it = mSpans.erase(it);
        } else {
            ++it;
        }
    }
    if (!removedRecords.empty()) {
        ++mMutationEpoch;
        if ((flags & Spanned::SPAN_INTERMEDIATE) == 0) {
            for (const auto& rec : removedRecords) {
                sendSpanRemoved(what, rec.start, rec.end);
            }
        }
        for (auto& rec : removedRecords) {
            disposeSpan(rec);
        }
    }
}

void SpannableStringBuilder::adjustSpansForReplace(int start, int end, int delta) {
    // The region [start, end) is replaced by text of length (end - start) + delta,
    // so the region's new right edge is newEnd = end + delta. Adjust each span's
    // two edges independently per Android's POINT/MARK anchor semantics
    // (Spanned.SPAN_POINT_MARK_MASK): a POINT edge follows text inserted at it
    // (lands at the new region end); a MARK edge stays anchored to the preceding
    // text (lands at the region start). Edges strictly past the region just shift
    // by delta; edges strictly before it are unchanged.
    //
    // Why: TextView's ChangeWatcher is attached as a whole-text
    // SPAN_INCLUSIVE_INCLUSIVE (= SPAN_MARK_POINT) span over [0, length]. The
    // previous geometric rule treated a span whose end sat exactly on the insert
    // point as "entirely before" (`r.end <= start`) and never grew it, so for an
    // EditText that started empty the watcher stayed degenerate [0, 0] forever.
    // getSpans(selPos, selPos, SpanWatcher) then skipped it for any selPos > 0,
    // so selection-cursor SpanWatcher notifications never reached the host
    // TextView and the selection highlight never repainted. (selectAll still
    // worked because its query starts at offset 0, which overlaps even [0, 0].)
    const int newEnd = end + delta;
    // Same-length in-place replacement: every offset maps to itself. Android's
    // change() anchors edges at the region start (SPAN_*_AT_START) or at the
    // new region end (end + nbNewChars == end when nbNewChars == 0), so each
    // in-region edge keeps its own position — the geometric POINT-push below
    // would instead move a POINT start edge from `start` to `end`, collapsing a
    // 1-char selection and killing the multi-tap cycle on the second press
    // (CTS MultiTapKeyListenerTest: the third press started a fresh session).
    if (delta == 0) {
        return;
    }
    for (auto& r : mSpans) {
        const int oldStart = r.start;
        const int oldEnd = r.end;
        // SPAN_POINT_MARK_MASK: start edge POINT = 0x20, end edge POINT = 0x02.
        const bool startIsPoint = (r.flags & 0x20) != 0;
        const bool endIsPoint   = (r.flags & 0x02) != 0;

        if (oldEnd > end) {
            r.end = oldEnd + delta;          // strictly past the old region: shift
        } else if (oldEnd >= start) {
            r.end = endIsPoint ? newEnd : start;  // inside/at region: follow or anchor
        } // else oldEnd < start: unchanged

        if (oldStart > end) {
            r.start = oldStart + delta;      // strictly past the old region: shift
        } else if (oldStart >= start) {
            r.start = startIsPoint ? newEnd : start;
        } // else oldStart < start: unchanged

        if (r.start > r.end) r.start = r.end;  // keep a valid (possibly empty) range
    }
}

SpannableStringBuilder& SpannableStringBuilder::append(const std::u16string&text,int flags){
    /*AOSP append(text) == replace(length(), length(), text): route through
      replace so TextWatchers fire and span edges adjust (MARK/POINT). The old
      raw mText.append bypassed both — a whole-text watcher span registered on
      an empty builder stayed degenerate [0,0] forever, so DynamicLayout never
      heard about appended text or spans added past offset 0.*/
    String s(text);
    replace((int)mText.length(), (int)mText.length(), s);
    return *this;
}

SpannableStringBuilder& SpannableStringBuilder::append(const std::u16string&text, const ParcelableSpan* what, int flags){
    /*Route the text through replace (TextWatchers fire, filters run — see
      the plain u16string overload above); the old raw mText.append bypassed
      the whole mutation pipeline. Mirrors the CharSequence span-variants
      below, which already append-then-setSpan.*/
    const int start = (int)mText.length();
    String s(text);
    replace((int)mText.length(), (int)mText.length(), s);
    if (what) {
        setSpan(what, start, (int)mText.length(), flags);
    }
    return *this;
}

SpannableStringBuilder& SpannableStringBuilder::append(const std::u16string& text, const std::vector<const ParcelableSpan*>& whats, int flags){
    const int start = (int)mText.length();
    String s(text);
    replace((int)mText.length(), (int)mText.length(), s);
    const int end = (int)mText.length();
    for(const ParcelableSpan* what : whats){
        if (what) setSpan(what, start, end, flags);
    }
    return *this;
}

Editable& SpannableStringBuilder::append(const CharSequence& text) {
    // AOSP append(text) == replace(length(), length(), text) — see the
    // std::u16string overload above for why the raw mText path is wrong.
    replace((int)mText.length(), (int)mText.length(), text);
    return *this;
}

SpannableStringBuilder& SpannableStringBuilder::append(const CharSequence& text, const ParcelableSpan* what, int flags) {
    int start = (int)mText.length();
    append(text);
    if (what) {
        setSpan(what, start, (int)mText.length(), flags);
    }
    return *this;
}

SpannableStringBuilder& SpannableStringBuilder::append(const CharSequence& text, const std::vector<const ParcelableSpan*>& whats, int flags) {
    int start = (int)mText.length();
    append(text);
    int end = (int)mText.length();
    for (const auto& what : whats) {
        if (what) {
            setSpan(what, start, end, flags);
        }
    }
    return *this;
}

Editable& SpannableStringBuilder::append(const CharSequence& text, int start, int end) {
    if (start < 0) start = 0;
    if (end > (int)text.length()) end = (int)text.length();
    if (start >= end) return *this;
    // AOSP: append(text, start, end) == replace(length(), length(), text, start, end)
    replace((int)mText.length(), (int)mText.length(), text, start, end);
    return *this;
}

Editable& SpannableStringBuilder::insert(int where, const CharSequence& text) {
    // Delegate to the 4-arg insert, which actually does mText.insert + shiftSpans.
    // (The previous body called the `std::string` overload, whose body is stubbed
    // out — so inserting a char via the Editable interface silently did nothing,
    // which broke Editor's commitText / on-the-fly replace and desynced the caret.)
    return insert(where, text, 0, (int)text.length());
}

// Android equivalent: delete(start, end)
// C++ cannot use the keyword `delete` as a method name.
SpannableStringBuilder& SpannableStringBuilder::deleteText(int start, int end) {
    SpannedString empty;
    replace(start, end, empty);
    return *this;
}

void SpannableStringBuilder::getChars(int start, int end, char16_t* dest, int destPos) const{
    // Copy mText[start, end) to dest[destPos, ...). The previous override used
    // wrong indices (`dest[i+destPos] = mText[start+i]`) which, for start != 0,
    // wrote out of bounds and corrupted the heap — surfacing later as garbage
    // span pointers in getSpans. Match SpannableStringInternal::getChars exactly.
    if (start >= end) return;
    const int len = (int)mText.length();
    if (start < 0) start = 0;
    if (end > len) end = len;
    for (int i = 0; i < end - start; i++) {
        dest[destPos + i] = mText[start + i];
    }
}

// Editable interface implementations
Editable& SpannableStringBuilder::replace(int st, int en, const CharSequence& text) {
    return replace(st, en, text, 0, (int)text.length());
}

Editable& SpannableStringBuilder::replace(int st, int en, const CharSequence& source, int srcStart, int srcEnd) {
    // The single text-mutation point (Android: SpannableStringBuilder.replace).
    // insert()/2-arg replace()/deleteText() all delegate here, so this is also the
    // single place that fires the TextWatcher spans (sendBefore/On/AfterToTextWatchers)
    // — without it, edits update the buffer but never notify the host TextView, so
    // typing doesn't refresh the screen.
    if (srcStart < 0) srcStart = 0;
    if (srcEnd > (int)source.length()) srcEnd = (int)source.length();
    if (st < 0) st = 0;
    if (en > (int)mText.length()) en = (int)mText.length();
    if (st > en) st = en;

    // Android SpannableStringBuilder.replace: run the attached InputFilters on the
    // replacement text BEFORE mutating. A filter returns an owned replacement
    // CharSequence (use it) or nullptr (keep the original). Intermediate results are
    // owned by us and deleted before returning; the borrowed `source` is never freed.
    const CharSequence* tb = &source;
    int tbstart = srcStart, tbend = srcEnd;
    CharSequence* ownedFilterResult = nullptr;
    for (size_t i = 0; i < m_filters.size(); i++) {
        CharSequence* repl = m_filters[i]->filter(
                const_cast<CharSequence*>(tb), tbstart, tbend, this, st, en);
        if (repl != nullptr) {
            delete ownedFilterResult; // previous intermediate is superseded
            ownedFilterResult = repl;
            tb = repl;
            tbstart = 0;
            tbend = (int)repl->length();
        }
    }

    const int replacedLen = en - st;
    const int insertLen = tbend - tbstart;
    if (insertLen == 0 && replacedLen == 0) {
        delete ownedFilterResult;
        return *this;   // nothing to insert or delete
    }

    // Snapshot the TextWatcher spans once (their pointer identity is stable; ranges
    // get adjusted below). Mirrors Android's sendBeforeToTextWatchers / sendToTextWatchers.
    auto watchers = getSpans(0, (int)mText.length(), make_span_filter<TextWatcher>());
    auto asWatcher = [](const ParcelableSpan* p) -> TextWatcher* {
        return dynamic_cast<TextWatcher*>(const_cast<ParcelableSpan*>(p));
    };
    /*AOSP change() walks its cached TextWatcher[] across all the notify phases and
      relies on GC to keep a watcher alive even after a callback removed it from the
      buffer. Under the raw-pointer span model a removed NoCopySpan can also be
      DELETED by its owner mid-change: Selection::removeMemory deletes its
      MemoryTextWatcher from inside a re-entrant setSelection (e.g. TextView's
      updateAfterEdit -> bringPointIntoView clamp runs synchronously inside
      onTextChanged), which would leave this snapshot dangling and crash the later
      dynamic_cast passes on freed memory. Skip entries that are no longer recorded
      in mSpans — a pure pointer lookup that never dereferences p — before every
      cast/call. (Divergence from AOSP: a watcher detached during this change does
      not receive the remaining phases; Java's object stays callable, a deleted C++
      one cannot.)
      getSpanStart() is O(spans) and fires per watcher per keystroke, so the
      guard baselines mMutationEpoch against the value captured when the
      SNAPSHOT was taken (bumped by every structural mSpans change): while no
      callback has touched the span set the phases skip the rescan. A
      per-phase baseline is NOT sufficient — a callback inside an earlier
      phase can free a watcher and leave the phase-local epoch untouched
      afterwards, wrongly validating the stale snapshot entry.*/
    auto isRecorded = [this](uint64_t epoch, const ParcelableSpan* p) {
        return mMutationEpoch == epoch || getSpanStart(p) >= 0;
    };
    /*Baseline the guard against the SNAPSHOT's epoch, not per-phase epochs: a
      phase-3 onTextChanged callback may tear down the TextView layout chain,
      whose ~DynamicLayout removes and deletes its ChangeWatcher span, and then
      take a fresh baseline at phase 4 — the phase-local epoch would match with
      no further mutation, short-circuit the membership check, and cast the
      dead watcher from the snapshot (CTS BaseKeyListenerTest.Backspace_withAlt
      crashed exactly there). Comparing against snapEpoch makes "no structural
      change since the snapshot" the shortcut condition; any mid-change
      mutation falls back to the getSpanStart liveness lookup. The common
      no-mutation edit still skips every rescan.*/
    const uint64_t snapEpoch = mMutationEpoch;

    // 1) beforeTextChanged
    {
        for (const ParcelableSpan* p : watchers) {
            if (!isRecorded(snapEpoch, p)) continue;
            if (TextWatcher* w = asWatcher(p)) {
                if (w->beforeTextChanged) w->beforeTextChanged(*this, st, replacedLen, insertLen);
            }
        }
    }

    // 2) mutate the buffer + adjust span ranges
    if (insertLen > 0) {
        /*AOSP TextUtils.getChars(cs, csStart, csEnd, mText, start): one bulk
          virtual getChars (String/SSB copy their whole buffer in a stroke)
          instead of insertLen charAt() virtual calls per replace() call —
          append() funnels every keystroke through here.*/
        std::u16string ins(insertLen, u'\0');
        tb->getChars(tbstart, tbend, &ins[0], 0);   // data() is const until C++17
        if (st < en) mText.replace(st, replacedLen, ins);
        else mText.insert(st, ins);
    } else if (st < en) {
        mText.erase(st, replacedLen);
    }
    /*AOSP change() -> removeSpansForChange (SpannableStringBuilder.java): when
      text is replaced, a span whose range lies entirely inside the replaced
      region and collapses to empty is REMOVED, and removeSpan broadcasts
      onSpanRemoved before the text watchers run (onSpanAdded/Changed go after).
      DynamicLayout depends on this: deleting the text that carried a
      ReplacementSpan must un-flag the block (getBlocksAlwaysNeedToBeRedrawn).
      Candidates are captured with pre-adjustment coordinates (the sweep must
      see the original range — post-adjust it is already degenerate and
      indistinguishable from a span that was always empty), then the ranges are
      adjusted, then the doomed spans are removed and notified so the span set
      is already consistent when the watcher's reflow reads the new text.
      Spans that were already zero-length before the edit (Selection markers)
      only moved; they are kept. A span exactly covering the replaced region
      survives the non-empty-replacement case (it ends up covering the
      replacement text), per AOSP's (textIsRemoved || spanStart > start ||
      spanEnd < end) guard.*/
    std::vector<std::pair<const ParcelableSpan*, std::pair<int, int>>> doomed;
    if (replacedLen > 0) {
        for (const auto& r : mSpans) {
            /* AOSP removeSpansForChange gates on
               (flags & SPAN_EXCLUSIVE_EXCLUSIVE) == SPAN_EXCLUSIVE_EXCLUSIVE:
               ONLY exclusive-exclusive spans are ever removed here. The first
               cut of this sweep dropped the gate, so a select-all + DEL erased
               the INCLUSIVE_INCLUSIVE whole-text ChangeWatchers (and any other
               flag flavour) along with the text — the buffer kept editing with
               zero watchers: no reflow, no invalidate, frozen UI until the
               next setText. AOSP has no "was non-empty" requirement either —
               a collapsed exclusive-exclusive span inside the region goes
               too; the zero-length spans that must survive (Selection
               markers, watchers) are MARK/POINT-anchored and never
               exclusive-exclusive. */
            const bool exclusiveExclusive = (r.flags & Spanned::SPAN_EXCLUSIVE_EXCLUSIVE)
                    == Spanned::SPAN_EXCLUSIVE_EXCLUSIVE;
            const bool inside = r.start >= st && r.end <= en;
            const bool collapses = insertLen == 0 || r.start > st || r.end < en;
            if (exclusiveExclusive && inside && collapses) {
                doomed.push_back({r.span, {r.start, r.end}});
            }
        }
    }
    adjustSpansForReplace(st, en, insertLen - replacedLen);
    if (!doomed.empty()) {
        /*Order matters under the raw-pointer span model: notify FIRST (the
          watcher's dynamic_cast touches the span object), free LAST — AOSP
          relies on GC here and orders freely. The records are detached from
          mSpans up front so the span set is already consistent when the
          watcher's reflow reads it back. The doomed set is hashed: the old
          nested scan was O(spans x doomed) per edit.*/
        std::vector<SpanRecord> removed;
        removed.reserve(doomed.size());
        std::unordered_set<const ParcelableSpan*> doomedSet;
        for (const auto& d : doomed) doomedSet.insert(d.first);
        bool erasedAny = false;
        for (auto it = mSpans.begin(); it != mSpans.end();) {
            if (doomedSet.count(it->span) > 0) {
                removed.push_back(*it);
                it = mSpans.erase(it);
                erasedAny = true;
            } else {
                ++it;
            }
        }
        if (erasedAny) ++mMutationEpoch;
        for (const auto& d : doomed) {
            sendSpanRemoved(d.first, d.second.first, d.second.second);
        }
        for (auto& r : removed) {
            disposeSpan(r);
        }
    }

    // Copy spans carried by the source CharSequence (when it is a Spanned) into this builder,
    // mapping source[tbstart..tbend) coords to dest[st..st+insertLen). Mirrors AOSP
    // SpannableStringBuilder.replace, which propagates the source's spans (e.g. pasting spanned
    // text brings its spans along). SPAN_PARAGRAPH spans whose end is not at a paragraph boundary
    // ('\n' or end-of-text) in the destination are dropped, matching AOSP's paragraph-style
    // validity enforcement.
    if (insertLen > 0) {
        if (const Spanned* srcSpanned = dynamic_cast<const Spanned*>(tb)) {
            auto srcSpans = srcSpanned->getSpans(tbstart, tbend, make_span_filter<ParcelableSpan>());
            for (const ParcelableSpan* span : srcSpans) {
                const int ss = srcSpanned->getSpanStart(span);
                const int se = srcSpanned->getSpanEnd(span);
                const int flags = srcSpanned->getSpanFlags(span);
                const int ndStart = st + (std::max(ss, tbstart) - tbstart);
                const int ndEnd   = st + (std::min(se, tbend)   - tbstart);
                if ((flags & Spanned::SPAN_PARAGRAPH) == Spanned::SPAN_PARAGRAPH) {
                    if (ndEnd != (int)mText.length()
                        && (ndEnd >= (int)mText.length() || mText[ndEnd] != u'\n')) {
                        continue;  // invalid paragraph span in the destination context -> discard
                    }
                }
                /*AOSP change(): "Add span only if this object is not yet used
                  as a span in this string" — getSpanStart(spans[i]) < 0. For
                  insert(src) of text whose spans are already in this builder,
                  the adjust pass has just MOVED the existing records, and
                  propagating again would duplicate them (AOSP's SpannedTest
                  .testAppend: insert(0, ss) leaves the span at [4,8) with no
                  copy at [0,4)).*/
                if (getSpanStart(span) >= 0) {
                    continue;
                }
                /*AOSP change() propagates the source's span REFERENCES for
                  every span type — safe under GC, impossible under raw
                  pointers: a NoCopySpan (watcher, selection marker) carried
                  here by pointer would dangle as soon as the source object
                  dies or drops the span. Only clone()-able spans propagate;
                  NoCopySpans stay behind with their owner (the copy
                  constructors' ignoreNoCopySpan flag makes the same call).*/
                if (dynamic_cast<const NoCopySpan*>(span) == nullptr) {
                    ParcelableSpan* clone = span->clone();
                    assert(clone && "owned span subclass forgot to override clone()");
                    if (clone) setSpan(clone, ndStart, ndEnd, flags);
                }
            }
        }
    }

    // 3) onTextChanged
    {
        for (const ParcelableSpan* p : watchers) {
            if (!isRecorded(snapEpoch, p)) continue;
            if (TextWatcher* w = asWatcher(p)) {
                if (w->onTextChanged) w->onTextChanged(*this, st, replacedLen, insertLen);
            }
        }
    }
    // 4) afterTextChanged
    {
        for (const ParcelableSpan* p : watchers) {
            if (!isRecorded(snapEpoch, p)) continue;
            if (TextWatcher* w = asWatcher(p)) {
                if (w->afterTextChanged) w->afterTextChanged(*this);
            }
        }
    }
    delete ownedFilterResult;
    return *this;
}

Editable& SpannableStringBuilder::insert(int where, const CharSequence& text, int start, int end) {
    // Insert = replace the empty range [where, where). Delegating keeps a single
    // mutation/TextWatcher-fire point in replace(...). adjustSpansForReplace with
    // start==end is equivalent to shiftSpans for the insert case.
    return replace(where, where, text, start, end);
}

Editable& SpannableStringBuilder::Delete(int start, int end) {
    deleteText(start, end);
    return *this;
}

Editable& SpannableStringBuilder::append(char16_t text) {
    mText += text;
    return *this;
}

void SpannableStringBuilder::clearSpans() {
    deleteAllOwnedSpans();
}

void SpannableStringBuilder::clear() {
    mText.clear();
    deleteAllOwnedSpans();
}

void SpannableStringBuilder::setFilters(InputFilter** filters, int count) {
    m_filters.clear();
    if (filters && count > 0) {
        m_filters.insert(m_filters.end(), filters, filters + count);
    }
}

InputFilter** SpannableStringBuilder::getFilters(int* outCount) const {
    *outCount = (int)m_filters.size();
    return const_cast<InputFilter**>(m_filters.data());
}

Appendable& SpannableStringBuilder::append(const char16_t* s, int start, int len) {
    mText.append(s + start, len);
    return *this;
}
}/* namespace cdroid */
