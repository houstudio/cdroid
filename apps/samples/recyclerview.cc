#include <cdroid.h>
#include <widgetEx/recyclerview/recyclerview.h>
#include <widgetEx/recyclerview/carousellayoutmanager.h>
#include <widgetEx/recyclerview/divideritemdecoration.h>
#include <widgetEx/recyclerview/itemtouchhelper.h>
#include <widgetEx/recyclerview/defaultitemanimator.h>
using namespace cdroid;

class MyAdapter:public RecyclerView::Adapter{
private:
    std::vector<std::string> items;
    RecyclerView*mRV;
    /* Phase-2 observer migration: the former self-registration (adapter
     * multiply-inheriting AdapterDataObserver) collapsed into a value
     * observer carrying the same LOGV callbacks. */
    RecyclerView::AdapterDataObserver mDataObserver;
public:
    class ViewHolder:public RecyclerView::ViewHolder {
    public:
        TextView* textView;
        ViewHolder(View* itemView):RecyclerView::ViewHolder(itemView){
            textView =(TextView*)itemView;// (itemView.findViewById(R.id.textView)
        }
    };

    MyAdapter(){
        mDataObserver.onItemRangeChangedPayload = [](int positionStart, int itemCount, void*){
            LOGV("positionStart=%d itemCount=%d",positionStart,itemCount);
        };
        mDataObserver.onItemRangeInserted = [](int positionStart, int itemCount){
            LOGV("positionStart=%d itemCount=%d",positionStart,itemCount);
        };
        registerAdapterDataObserver(mDataObserver);
    }
    MyAdapter(const std::vector<std::string>& items):MyAdapter(){
        this->items = items;
    }
    MyAdapter::ViewHolder* onCreateViewHolder(ViewGroup* parent, int viewType) {
        TextView* view =new TextView(&App::getInstance()); view->setText("" );
        view->setBackgroundColor(0xff234567);
        view->setGravity(Gravity::CENTER);
        view->setFocusableInTouchMode(true);
        view->setLayoutParams(new LayoutParams(LayoutParams::MATCH_PARENT,60));//LayoutParams::MATCH_PARENT))
        //view->setLayoutParams(new LayoutParams(640,LayoutParams::MATCH_PARENT));
        return new ViewHolder(view);
    }

    void onBindViewHolder(RecyclerView::ViewHolder& holder, int position)override{
	    std::string item = items.at(position);
	    TextView*textView = ((MyAdapter::ViewHolder&)holder).textView;
        textView->setText(item);
	    textView->setId(position);
	    textView->setOnClickListener([position](View&v){
	        RecyclerView*rv =  (RecyclerView*)v.getParent();
	        RecyclerView::LayoutManager*mgr = rv->getLayoutManager();
	        RecyclerView::LayoutParams*lp=(RecyclerView::LayoutParams*)v.getLayoutParams();
	        int pos= mgr->getPosition(&v);
	        LOGD("click item positon=%d holder lp=%p",position,lp);
	    });
    }
    void remove(int idx){
        items.erase(items.begin()+idx);
        notifyItemRemoved(idx);
    }
    void removeRange(int idx, int count){
        items.erase(items.begin()+idx, items.begin()+idx+count);
        notifyItemRangeRemoved(idx, count);
    }
    void insertRange(int idx, int count){
        for (int k = 0; k < count; k++) items.insert(items.begin()+idx, "RANGE row " + std::to_string(k));
        notifyItemRangeInserted(idx, count);
    }
    void insert(int idx, const std::string&str){
        items.insert(items.begin()+idx, str);
        notifyItemInserted(idx);
    }
    void add(const std::string&str){
        items.push_back(str);
        notifyItemInserted(items.size()-1);
    }
    int getItemCount()override {
        return items.size();
    }
    void setData(const std::vector<std::string>&itms){
        items =itms;
        notifyDataSetChanged();
    }
    long getItemId(int position)override {return position;}
};

class SimpleCallback: public ItemTouchHelper::SimpleCallback{
private:
    MyAdapter*mAdapter;
public:
    SimpleCallback(MyAdapter*adapter):ItemTouchHelper::SimpleCallback(
        ItemTouchHelper::LEFT | ItemTouchHelper::RIGHT|ItemTouchHelper::UP|ItemTouchHelper::DOWN,
        ItemTouchHelper::LEFT | ItemTouchHelper::RIGHT|ItemTouchHelper::UP|ItemTouchHelper::DOWN){
        mAdapter = adapter;
    }
    bool onMove(RecyclerView& recyclerView,RecyclerView::ViewHolder& viewHolder,RecyclerView::ViewHolder& target)override{
        const int fromPosition=viewHolder.getAbsoluteAdapterPosition();
        const int toPosition=target.getAbsoluteAdapterPosition();
        mAdapter->notifyItemMoved(fromPosition, toPosition);
        return true;
    }

    void onSwiped(RecyclerView::ViewHolder& viewHolder, int direction)override{
        const int swipedPosition = viewHolder.getAbsoluteAdapterPosition();
        LOGD("direction=%d swipedPosition=%d",direction,swipedPosition);
        mAdapter->remove(swipedPosition);
        mAdapter->notifyItemRemoved(swipedPosition);
    }
    int interpolateOutOfBoundsScroll(RecyclerView& recyclerView, int viewSize, 
           int viewSizeOutOfBounds, int totalSize, int64_t msSinceStartScroll) override{
        const int maxScroll = recyclerView.getHeight() / 2;
        const float decay = 0.6f;
        const int delta = (int) (viewSizeOutOfBounds * decay);
        if (delta < 0) {
            return std::max(delta, -maxScroll);
        } else {
            return std::min(delta, maxScroll);
        }
    }
};
int main(int argc,const char*argv[]){
    App app(argc,argv);
    std::string hammer;
    int spanCount = argc;
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--rv-hammer=", 12) == 0) {
            hammer = argv[i] + 12;
            spanCount--;  // tool arguments are not layout columns
        }
    }
    Window*w=new Window(0,0,-1,-1);
    w->setBackgroundColor(0xFF112233);
    RecyclerView*rv=new RecyclerView(&App::getInstance());
    rv->setLayoutManager(std::make_unique<GridLayoutManager>(&app,spanCount));
    rv->getLayoutManager()->setItemPrefetchEnabled(true);
    auto ps = new LinearSnapHelper();//PagerSnapHelper();
    ps->attachToRecyclerView(rv);
    MyAdapter*adapter = new MyAdapter();
    SimpleCallback*cbk = new SimpleCallback(adapter);
    ItemTouchHelper*touchhelper=new ItemTouchHelper(cbk);
    touchhelper->attachToRecyclerView(rv);
    rv->getRecycledViewPool().setMaxRecycledViews(0,64);
    rv->setAdapter(adapter);
    rv->setItemAnimator(new DefaultItemAnimator());
    DividerItemDecoration* decoration = new DividerItemDecoration(&app, LinearLayout::VERTICAL);

    for(int i=0;i<100;i++){
        adapter->add(std::string("string ")+std::to_string(i));
    }
    rv->setVerticalScrollbarThumbDrawable(new InsetDrawable(new ColorDrawable(0xFF00FF00),8,50,0,0));
    rv->setVerticalScrollbarTrackDrawable(new ColorDrawable(0xFF112233));
    rv->setVerticalScrollBarEnabled(true);
    rv->setScrollbarFadingEnabled(false);
    rv->setScrollBarSize(16);
    rv->setOverScrollMode(View::OVER_SCROLL_ALWAYS);
    rv->setScrollBarStyle(View::SCROLLBARS_INSIDE_INSET);
    //rv->setScrollBarStyle(View::SCROLLBARS_OUTSIDE_OVERLAY);
    rv->setScrollBarStyle(View::SCROLLBARS_OUTSIDE_OVERLAY);
    decoration->setDrawable(new ColorDrawable(0xFFFF0000));
    rv->addItemDecoration(decoration);
    w->addView(rv);
    /* Hammers, opt-in via --rv-hammer=<name> (run without one for the plain
     * demo). Each exercises one RecyclerView scenario end-to-end and exits 0
     * when done; HEADDUMP lines in stdout show the viewport bookkeeping.
     *   head-insert : 5 x insert(0), settle, smooth-scroll back to top
     *                 (upstream anchors the viewport; new rows wait above it)
     *   mid-insert  : 5 x insert(5) - predictive appearance + row shifts
     *   remove      : 5 x remove(5) - disappearance + shift-in animations
     *   move        : notifyItemMoved + remove + insert mix (OpReorderer paths)
     *   smooth      : smoothScrollToPosition far end and back
     */
    if (!hammer.empty()) {
        auto dumpChildren = [rv](const char* tag) {
            std::string line;
            for (int i = 0; i < rv->getChildCount(); i++) {
                View* c = rv->getChildAt(i);
                TextView* tv = dynamic_cast<TextView*>(c);
                line += " [p" + std::to_string(rv->getChildLayoutPosition(c)) + "]"
                      + (tv ? tv->getText() : std::string("?"));
            }
            LOGD("HEADDUMP %s: %s", tag, line.c_str());
        };
        auto step = std::make_shared<int>(0);
        /* Shared holder: a self-referencing std::function (lambda capturing
         * &itself) dangles when the function reassigns its own storage.
         * Note: holder and lambda form a reference cycle; the ~48B block it
         * leaks at exit(0) is this demo's own exit-path residue, harmless. */
        auto tick = std::make_shared<std::function<void()>>();
        if (hammer == "head-insert") {
            *tick = [rv, adapter, step, tick, dumpChildren]() {
                if (*step >= 5) { App::getInstance().exit(0); return; }
                adapter->insert(0, "HEAD row " + std::to_string(*step));
                dumpChildren("right-after-insert");
                rv->postDelayed([rv, tick, dumpChildren]() {
                    dumpChildren("settled");
                    rv->smoothScrollToPosition(0);
                    rv->postDelayed([rv, tick, dumpChildren]() {
                        dumpChildren("after-scroll-to-top");
                        rv->postDelayed(*tick, 1200);
                    }, 1200);
                }, 800);
                (*step)++;
            };
        } else if (hammer == "mid-insert") {
            *tick = [rv, adapter, step, tick, dumpChildren]() {
                if (*step >= 5) { App::getInstance().exit(0); return; }
                adapter->insert(5, "MID row " + std::to_string(*step));
                dumpChildren("right-after-insert");
                rv->postDelayed([rv, tick, dumpChildren]() {
                    dumpChildren("settled");
                    rv->postDelayed(*tick, 1200);
                }, 800);
                (*step)++;
            };
        } else if (hammer == "remove") {
            *tick = [rv, adapter, step, tick, dumpChildren]() {
                if (*step >= 5) { App::getInstance().exit(0); return; }
                adapter->remove(5);
                dumpChildren("right-after-remove");
                rv->postDelayed([rv, tick, dumpChildren]() {
                    dumpChildren("settled");
                    rv->postDelayed(*tick, 2000);
                }, 800);
                (*step)++;
            };
        } else if (hammer == "move") {
            *tick = [rv, adapter, step, tick, dumpChildren]() {
                if (*step >= 5) { App::getInstance().exit(0); return; }
                adapter->notifyItemMoved(10, 12);        // reorder path (swapMoveRemove et al)
                dumpChildren("right-after-move");
                rv->postDelayed([rv, adapter, tick, dumpChildren]() {
                    adapter->removeRange(5, 3);
                    dumpChildren("right-after-remove");
                    rv->postDelayed([rv, adapter, tick, dumpChildren]() {
                        adapter->insertRange(5, 2);
                        dumpChildren("right-after-insert");
                        rv->postDelayed([rv, tick, dumpChildren]() {
                            dumpChildren("settled");
                            rv->postDelayed(*tick, 2000);
                        }, 800);
                    }, 800);
                }, 800);
                (*step)++;
            };
        } else if (hammer == "smooth") {
            *tick = [rv, tick]() {
                rv->smoothScrollToPosition(90);
                rv->postDelayed([rv, tick]() {
                    rv->smoothScrollToPosition(0);
                    rv->postDelayed([]() { App::getInstance().exit(0); }, 2500);
                }, 2500);
            };
        } else {
            LOGW("unknown --rv-hammer=%s (head-insert|mid-insert|remove|smooth)", hammer.c_str());
            App::getInstance().exit(1);
        }
        rv->postDelayed(*tick, 2000);
    }
    app.exec();
}
