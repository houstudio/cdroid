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
#ifndef __CONCAT_ADAPTER_H__
#define __CONCAT_ADAPTER_H__
#include <core/cdroidefs.h>

#include <stdexcept>
#include <utility>
#include <vector>
#include <widgetEx/recyclerview/recyclerview.h>

namespace cdroid {

class ConcatAdapterController;

/**
 * Port of androidx.recyclerview.widget.ConcatAdapter: an Adapter that
 * presents the content of multiple adapters in sequence.
 *
 * Note: setHasStableIds and setStateRestorationPolicy are shadowed (not
 * virtual upstream-down) to throw, like the upstream overrides; call them
 * through a ConcatAdapter reference, and control the behavior via Config.
 */
class CDROID_PUBLIC_API ConcatAdapter : public RecyclerView::Adapter {
public:
    /** Holds the configuration for the ConcatAdapter. */
    class CDROID_PUBLIC_API Config {
    public:
        enum StableIdMode {
            /** All adapters do not have stable ids. */
            NO_STABLE_IDS,
            /**
             * Each adapter gets its own stable id pool; ids are guaranteed
             * not to clash between adapters.
             */
            ISOLATED_STABLE_IDS,
            /**
             * All adapters share the same stable id pool - clashes between
             * them are the caller's responsibility.
             */
            SHARED_STABLE_IDS
        };

        /** Indicates whether the view type isolation is enabled. */
        const bool isolateViewTypes;
        /** Defines how stable ids are handled. */
        const StableIdMode stableIdMode;

        static const Config DEFAULT;

        Config(bool isolateViewTypes, StableIdMode stableIdMode)
            : isolateViewTypes(isolateViewTypes), stableIdMode(stableIdMode) {
        }

        class CDROID_PUBLIC_API Builder {
        private:
            bool mIsolateViewTypes = DEFAULT.isolateViewTypes;
            StableIdMode mStableIdMode = DEFAULT.stableIdMode;
        public:
            /** Sets whether view types should be isolated (default true). */
            Builder& setIsolateViewTypes(bool isolateViewTypes) {
                mIsolateViewTypes = isolateViewTypes;
                return *this;
            }
            /** Sets the stable id mode (default NO_STABLE_IDS). */
            Builder& setStableIdMode(StableIdMode stableIdMode) {
                mStableIdMode = stableIdMode;
                return *this;
            }
            Config build() {
                return Config(mIsolateViewTypes, mStableIdMode);
            }
        };
    };

    static constexpr const char* TAG = "ConcatAdapter";

private:
    /** The controller that orchestrates the wrapped adapters. */
    ConcatAdapterController* mController;
public:
    ConcatAdapter(std::vector<RecyclerView::Adapter*> adapters);
    ConcatAdapter(const Config& config, std::vector<RecyclerView::Adapter*> adapters);
    ~ConcatAdapter() override;

    /** Appends the given adapter, returning whether it was added. */
    bool addAdapter(RecyclerView::Adapter* adapter);
    /** Adds the given adapter at the given index. */
    bool addAdapter(int index, RecyclerView::Adapter* adapter);
    /** Removes the given adapter, returning whether it was removed. */
    bool removeAdapter(RecyclerView::Adapter* adapter);

    int getItemViewType(int position) override;
    RecyclerView::ViewHolder* onCreateViewHolder(ViewGroup* parent, int viewType) override;
    void onBindViewHolder(RecyclerView::ViewHolder& holder, int position) override;

    /** Forbidden on ConcatAdapter - control it through the Config. */
    void setHasStableIds(bool hasStableIds) {
        (void) hasStableIds;
        throw std::logic_error(
                "Calling setHasStableIds is not allowed on the ConcatAdapter. "
                "Use the Config object passed in the constructor to control this "
                "behavior");
    }

    /** Forbidden on ConcatAdapter - inferred from the added adapters. */
    void setStateRestorationPolicy(StateRestorationPolicy strategy) {
        (void) strategy;
        throw std::logic_error(
                "Calling setStateRestorationPolicy is not allowed on the ConcatAdapter."
                " This value is inferred from added adapters");
    }

    long getItemId(int position) override;

    /** Internal pass-through used by the controller. */
    void internalSetStateRestorationPolicy(StateRestorationPolicy strategy) {
        RecyclerView::Adapter::setStateRestorationPolicy(strategy);
    }

    int getItemCount() override;

    bool onFailedToRecycleView(RecyclerView::ViewHolder& holder) override;
    void onViewAttachedToWindow(RecyclerView::ViewHolder& holder) override;
    void onViewDetachedFromWindow(RecyclerView::ViewHolder& holder) override;
    void onViewRecycled(RecyclerView::ViewHolder& holder) override;
    void onAttachedToRecyclerView(RecyclerView& recyclerView) override;
    void onDetachedFromRecyclerView(RecyclerView& recyclerView) override;

    /** Returns an unmodifiable copy of the adapters currently in this ConcatAdapter. */
    std::vector<RecyclerView::Adapter*> getAdapters() const;

    /**
     * Finds the position of a ViewHolder relative to the given local
     * adapter.
     */
    int findRelativeAdapterPositionIn(RecyclerView::Adapter& adapter,
            RecyclerView::ViewHolder& viewHolder, int localPosition) const;

    /**
     * Queries the relative index of the wrapped adapter that holds the given
     * global position together with the local position in it.
     */
    std::pair<RecyclerView::Adapter*, int> getWrappedAdapterAndPosition(int globalPosition);
};

} /*endof namespace*/
#endif /*__CONCAT_ADAPTER_H__*/
