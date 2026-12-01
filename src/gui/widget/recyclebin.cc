/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#include <widget/recyclebin.h>
#include <widget/abslistview.h>
#include <cdtypes.h>
#include <cdlog.h>
#include <algorithm>

namespace cdroid {

RecycleBin::RecycleBin(AbsListView*lv){
    LV=lv;
    mFirstActivePosition=0;
    mViewTypeCount=0;
}

RecycleBin::~RecycleBin() {
    // Runs from ~AbsListView's body, while mChildren is still intact, so
    // removeFromTreeIfPresent can still unhook a temp-detached scrap view
    // before it is freed. mActiveViews is cleared WITHOUT deleting: those
    // are the live children, owned and freed by ~ViewGroup.
    clear();
    removeSkippedScrap();
    mActiveViews.clear();
}

Adapter*RecycleBin::getAdapter(){
    return LV->mAdapter;
}

void RecycleBin::setViewTypeCount(int viewTypeCount) {
    LOGE_IF(viewTypeCount < 1,"Can't have a viewTypeCount(%d) < 1",viewTypeCount);
    //noinspection unchecked
    // AOSP replaces the scrap array wholesale (AbsListView RecycleBin.setViewTypeCount);
    // appending would grow K x V empty piles after K setAdapter calls. Callers run
    // mRecycler->clear() first, so the piles being dropped are already empty.
    mScrapViews.clear();
    for (int i = 0; i < viewTypeCount; i++) {
        mScrapViews.push_back(std::vector<View*>());
    }
    mCurrentScrap=&mScrapViews.at(0);
    mViewTypeCount = viewTypeCount;
}

void RecycleBin::markChildrenDirty() {
    const size_t typeCount = mScrapViews.size();//mViewTypeCount;
    for (size_t i = 0; i < typeCount; i++) {
 	    std::vector<View*>& scrap = mScrapViews[i];
        int scrapCount = scrap.size();
        for (int j = 0; j < scrapCount; j++) {
            scrap[j]->forceLayout();
        }
    }

    if (mTransientStateViews.size()) {
        size_t count = mTransientStateViews.size();
        for (size_t i = 0; i < count; i++) {
            mTransientStateViews.valueAt(i)->forceLayout();
        }
    }
    if (mTransientStateViewsById.size()) {
        size_t count = mTransientStateViewsById.size();
        for (size_t i = 0; i < count; i++) {
            mTransientStateViewsById.valueAt(i)->forceLayout();
        }
    }
}

void RecycleBin::clear() {
    for (size_t i = 0; i < mScrapViews.size(); i++) {
        std::vector<View*>& scrap = mScrapViews[i];
        clearScrap(scrap);
    }
    clearTransientStateViews();
}

void RecycleBin::fillActiveViews(int childCount, int firstActivePosition) {
    if (mActiveViews.size() < childCount) {
        mActiveViews.resize(childCount);
    }
    // AOSP swaps in a fresh array when it grows; slots it does not overwrite
    // (headers/footers are skipped) keep the previous fill's values — safe
    // under GC, but here a stale slot can hold a view that has since been
    // deleted, and scrapActiveViews would resurrect it into mChildren
    // (dangling child -> deferred selection notify dispatched into a corpse).
    std::fill(mActiveViews.begin(), mActiveViews.begin() + childCount, nullptr);
    mFirstActivePosition = firstActivePosition;
    //noinspection MismatchedReadAndWriteOfArray
    for (int i = 0; i < childCount; i++) {
        View* child = LV->getChildAt(i);
        AbsListView::LayoutParams* lp = (AbsListView::LayoutParams*) child->getLayoutParams();
        // Don't put header or footer views into the scrap heap
        if (lp != nullptr && lp->viewType != AdapterView::ITEM_VIEW_TYPE_HEADER_OR_FOOTER) {
            // Note:  We do place AdapterView.ITEM_VIEW_TYPE_IGNORE in active views.
            //        However, we will NOT place them into scrap views.
            mActiveViews[i] = child;
            // Remember the position so that setupChild() doesn't reset state.
            lp->scrappedFromPosition = firstActivePosition + i;
        }
    }
}

View* RecycleBin::getActiveView(int position) {
    int index = position - mFirstActivePosition;
    if (index >=0 && index < mActiveViews.size()) {
        View* match = mActiveViews[index];
        mActiveViews[index] = nullptr;
        LOGV("position=%d view=%p",position,match);
        return match;
    }
    return nullptr;
}

View* RecycleBin::getTransientStateView(int position) {
    if (getAdapter() != nullptr && LV->mAdapterHasStableIds && mTransientStateViewsById.size()) {
        long id = getAdapter()->getItemId(position);
        View* result = mTransientStateViewsById.get(id);
        mTransientStateViewsById.remove(id);
        return result;
    }
    if (mTransientStateViews.size()) {
        int index = mTransientStateViews.indexOfKey(position);
        if (index >= 0) {
            View* result = mTransientStateViews.valueAt(index);
            mTransientStateViews.removeAt(index);
            return result;
        }
    }
    return nullptr;
}

void RecycleBin::clearTransientStateViews() {
    SparseArray<View*>& viewsByPos = mTransientStateViews;
    if (viewsByPos.size()) {
        const int N = (int)viewsByPos.size();
        for (int i = 0; i < N; i++) {
            View* v = viewsByPos.valueAt(i);
            removeFromTreeIfPresent(v);
            delete v;  // AOSP: GC collects the dropped transient view
        }
        viewsByPos.clear();
    }

    SparseArray<View*>& viewsById = mTransientStateViewsById;
    if (viewsById.size()) {
        const int N = (int)viewsById.size();
        for (int i = 0; i < N; i++) {
            View* v = viewsById.valueAt(i);
            removeFromTreeIfPresent(v);
            delete v;  // AOSP: GC collects the dropped transient view
        }
        viewsById.clear();
    }
}

View* RecycleBin::getScrapView(int position) {
    int whichScrap = getAdapter()->getItemViewType(position);
    if (whichScrap < 0) {
        return nullptr;
    }
    if (mViewTypeCount == 1) {
        return retrieveFromScrap(*mCurrentScrap, position);
    } else if (whichScrap < mScrapViews.size()) {
        return retrieveFromScrap(mScrapViews[whichScrap], position);
    }
    return nullptr;
}

void RecycleBin::addScrapView(View* scrap, int position) {
    AbsListView::LayoutParams* lp = (AbsListView::LayoutParams*) scrap->getLayoutParams();
    if (lp == nullptr) {
        // Can't recycle, but we don't know anything about the view.
        // Ignore it completely.
        return;
    }

    lp->scrappedFromPosition = position;

    // Remove but don't scrap header or footer views, or views that
    // should otherwise not be recycled.
    int viewType = lp->viewType;
    if (!shouldRecycleViewType(viewType)) {
        // Can't recycle. If it's not a header or footer, which have
        // special handling and should be ignored, then skip the scrap
        // heap and we'll fully detach the view later.
        if (viewType != AdapterView::ITEM_VIEW_TYPE_HEADER_OR_FOOTER) {
            getSkippedScrap().push_back(scrap);
        }
        return;
    }

    scrap->dispatchStartTemporaryDetach();

    // The the accessibility state of the view may change while temporary
    // detached and we do not allow detached views to fire accessibility
    // events. So we are announcing that the subtree changed giving a chance
    // to clients holding on to a view in this subtree to refresh it.
    LV->notifyViewAccessibilityStateChangedIfNeeded(AccessibilityEvent::CONTENT_CHANGE_TYPE_SUBTREE);

    // Don't scrap views that have transient state.
    bool scrapHasTransientState = scrap->hasTransientState();
    if (scrapHasTransientState) {
        if (getAdapter() && LV->mAdapterHasStableIds) {
            // If the adapter has stable IDs, we can reuse the view for
            // the same data.
            mTransientStateViewsById.put(lp->itemId, scrap);
        } else if (!LV->mDataChanged) {
            // If the data hasn't changed, we can reuse the views at
            // their old positions.
            mTransientStateViews.put(position, scrap);
        } else {
            // Otherwise, we'll have to remove the view and start over.
            clearScrapForRebind(scrap);
            getSkippedScrap().push_back(scrap);
        }
    } else {
        clearScrapForRebind(scrap);
        if (mViewTypeCount == 1) {
            mCurrentScrap->push_back(scrap);//mScrapViews[0].push_back(scrap);
        } else {
            mScrapViews[viewType].push_back(scrap);
        }
        if (mRecyclerListener)mRecyclerListener(*scrap);
    }
}

std::vector<View*>& RecycleBin::getSkippedScrap() {
    LOGV("mSkippedScrap.size=%d",mSkippedScrap.size());
    return mSkippedScrap;
}

void RecycleBin::removeSkippedScrap() {
    size_t count = mSkippedScrap.size();
    for (size_t i = 0; i < count; i++) {
        View* v = mSkippedScrap[i];
        removeFromTreeIfPresent(v);
        delete v;  // AOSP: GC collects the skipped (non-recyclable) view
    }
    mSkippedScrap.clear();
}

void RecycleBin::scrapActiveViews() {
    std::vector<View*>& activeViews = mActiveViews;
    bool multipleScraps = mViewTypeCount > 1;

    std::vector<View*>* scrapViews = mCurrentScrap;   // AOSP rebinding local: a POINTER, not a reference
    const int count = (int)activeViews.size();
    for (int i = count - 1; i >= 0; i--) {
        View* victim = activeViews[i];
        if (victim == nullptr)continue;
        AbsListView::LayoutParams *lp= (AbsListView::LayoutParams*)victim->getLayoutParams();
        int whichScrap = lp->viewType;

        activeViews[i] = nullptr;

        if (victim->hasTransientState()) {
            // Store views with transient state for later use.
            victim->dispatchStartTemporaryDetach();

            if (getAdapter()!= nullptr && LV->mAdapterHasStableIds) {
                long id = getAdapter()->getItemId(mFirstActivePosition + i);
                mTransientStateViewsById.put(id, victim);
            } else if (!LV->mDataChanged) {
                mTransientStateViews.put(mFirstActivePosition + i, victim);
            } else if (whichScrap != AdapterView::ITEM_VIEW_TYPE_HEADER_OR_FOOTER) {
                // The data has changed, we can't keep this view.
                removeFromTreeIfPresent(victim);
                delete victim;  // AOSP: GC collects the discarded view
            }
        } else if (!shouldRecycleViewType(whichScrap)) {
            // Discard non-recyclable views except headers/footers.
            if (whichScrap != AdapterView::ITEM_VIEW_TYPE_HEADER_OR_FOOTER) {
                removeFromTreeIfPresent(victim);
                delete victim;  // AOSP: GC collects the discarded view
            }
        } else {
            // Store everything else on the appropriate scrap heap.
            if (multipleScraps) {
                scrapViews = &mScrapViews[whichScrap];
            }

            lp->scrappedFromPosition = mFirstActivePosition + i;
            removeFromTreeIfPresent(victim);
            scrapViews->push_back(victim);//add(victim);

            if (mRecyclerListener) mRecyclerListener(*victim);
        }
    }
    pruneScrapViews();
}


void RecycleBin::fullyDetachScrapViews() {
    size_t viewTypeCount = mViewTypeCount;
    for (size_t i = 0; i < viewTypeCount; ++i) {
        std::vector<View*>& scrapPile = mScrapViews[i];
        for (int j = int(scrapPile.size() - 1); j >= 0; j--) {
            View* view = scrapPile[j];
            if (view->isTemporarilyDetached()) {
                removeFromTreeIfPresent(view);
            }
        }
    }
}


void RecycleBin::pruneScrapViews() {
    size_t maxViews = mActiveViews.size();
    size_t viewTypeCount = mViewTypeCount;
    for (size_t i = 0; i < viewTypeCount; ++i) {
        std::vector<View*>& scrapPile = mScrapViews[i];
        size_t size = scrapPile.size();
        while (size > maxViews) {
            View* v = scrapPile[--size];
            scrapPile.erase(scrapPile.begin() + size);
            // AOSP drops the reference and lets GC collect. Here the pruned
            // view must also leave mChildren (scrap views taken by
            // trackMotionScroll are only TEMP-detached and still sit in it)
            // before it is freed — otherwise the child array keeps a corpse.
            removeFromTreeIfPresent(v);
            delete v;
        }
    }

    SparseArray<View*>& transViewsByPos = mTransientStateViews;
    if (transViewsByPos.size()) {
        for (int i = 0; i < transViewsByPos.size(); i++) {
            View* v = transViewsByPos.valueAt(i);
            if (!v->hasTransientState()) {
                removeFromTreeIfPresent(v);
                transViewsByPos.removeAt(i);
                i--;
                delete v;  // AOSP: GC collects the removed transient view
            }
        }
    }

    SparseArray<View*>& transViewsById = mTransientStateViewsById;
    if (transViewsById.size()) {
        for (int i = 0; i < transViewsById.size(); i++) {
            View* v = transViewsById.valueAt(i);
            if (!v->hasTransientState()) {
                removeFromTreeIfPresent(v);
                transViewsById.removeAt(i);
                i--;
                delete v;  // AOSP: GC collects the removed transient view
            }
        }
    }
}

void RecycleBin::reclaimScrapViews(std::vector<View*>& views) {
    // AOSP adds the scrap piles ONTO the caller's list (tail-first for the
    // single-type pile, insert-at-front per pile otherwise). The old
    // `views = mScrapViews[0]` REPLACED the vector, wiping the on-screen
    // children reclaimViews had just collected whenever viewTypeCount == 1
    // — the common single-view-type adapter case.
    if (mViewTypeCount == 1) {
        std::vector<View*>& scrapPile = mScrapViews[0];
        for (size_t i = scrapPile.size(); i > 0; --i) {
            views.push_back(scrapPile[i - 1]);
        }
    } else {
        for (size_t i = 0; i < mViewTypeCount; ++i) {
            std::vector<View*>& scrapPile = mScrapViews[i];
            views.insert(views.begin(),scrapPile.begin(),scrapPile.end());
        }
    }
}

void RecycleBin::setCacheColorHint(int color) {
    const size_t typeCount = mScrapViews.size();//mViewTypeCount;
    for (size_t i = 0; i < typeCount; i++) {
        std::vector<View*>& scrap = mScrapViews[i];
        size_t scrapCount = scrap.size();
        for (size_t j = 0; j < scrapCount; j++) {
            scrap[j]->setDrawingCacheBackgroundColor(color);
        }
    }

    // Just in case this is called during a layout pass
    size_t count = mActiveViews.size();
    for (size_t i = 0; i < count; ++i) {
        View* victim = mActiveViews[i];
        if (victim != nullptr) {
            victim->setDrawingCacheBackgroundColor(color);
        }
    }
}

View* RecycleBin::retrieveFromScrap(std::vector<View*>& scrapViews, int position) {
    const size_t size = scrapViews.size();
    if (size > 0) {
        // See if we still have a view for this position or ID.
        // Traverse backwards to find the most recently used scrap view
        for (int i = int(size - 1); i >= 0; i--) {
            View* view = scrapViews[i];
            AbsListView::LayoutParams* params =(AbsListView::LayoutParams*) view->getLayoutParams();

            if (LV->mAdapterHasStableIds) {
                long id = getAdapter()->getItemId(position);
                if (id == params->itemId) {
		            View*scrap=scrapViews[i];
                    scrapViews.erase(scrapViews.begin()+i);//remove(i);
                    return scrap;
                }
            } else if (params->scrappedFromPosition == position) {
                View* scrap = scrapViews[i];
                scrapViews.erase(scrapViews.begin()+i);
                clearScrapForRebind(scrap);
                return scrap;
            }
        }
        View* scrap =scrapViews[size-1];
       	scrapViews.erase(scrapViews.begin()+size-1);
        clearScrapForRebind(scrap);
        return scrap;
    } else {
        return nullptr;
    }
}

void RecycleBin::clearScrap(std::vector<View*>& scrap) {
    const size_t scrapCount = scrap.size();
    for (size_t j = 0; j < scrapCount; j++) {
        View*v=scrap[scrapCount - 1 - j];
        scrap.erase(scrap.begin()+scrapCount - 1 - j);
        // AOSP removeDetachedView expects the view to be out of the child
        // array already (detachViewFromParent); scrap views taken by
        // trackMotionScroll are only TEMPORARY-detached and still sit in
        // mChildren — deleting one without removing it left a dangling entry
        // (crash: deferred selection notify dispatched into a freed child).
        removeFromTreeIfPresent(v);
        delete v;
    }
}

void RecycleBin::clearScrapForRebind(View* view) {
    LOGV("view=%p %d",view,mScrapViews[0].size());
    view->clearAccessibilityFocus();
    view->setAccessibilityDelegate(nullptr);
}

void RecycleBin::removeFromTreeIfPresent(View* v) {
    const int idx = LV->indexOfChild(v);
    if (idx >= 0) LV->removeViewAt(idx);
    else removeDetachedView(v, false);
}

void RecycleBin::forgetViews(const std::vector<View*>& views) {
    if (views.empty()) return;
    for (View* v : views) {
        for (View*& slot : mActiveViews) {
            if (slot == v) slot = nullptr;
        }
        for (std::vector<View*>& pile : mScrapViews) {
            pile.erase(std::remove(pile.begin(), pile.end(), v), pile.end());
        }
        mSkippedScrap.erase(std::remove(mSkippedScrap.begin(), mSkippedScrap.end(), v),
                            mSkippedScrap.end());
        for (int i = int(mTransientStateViews.size()) - 1; i >= 0; i--) {
            if (mTransientStateViews.valueAt(i) == v) mTransientStateViews.removeAt(i);
        }
        for (int i = int(mTransientStateViewsById.size()) - 1; i >= 0; i--) {
            if (mTransientStateViewsById.valueAt(i) == v) mTransientStateViewsById.removeAt(i);
        }
    }
}

void RecycleBin::removeDetachedView(View* child, bool animate) {
    child->setAccessibilityDelegate(nullptr);
    LV->removeDetachedView(child, animate);
}

}//namespace
