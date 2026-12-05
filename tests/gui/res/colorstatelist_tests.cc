#include <gtest/gtest.h>
#include <widget/internal_R.h>
#include <cdroid.h>

using namespace cdroid;

class COLORSTATESET:public testing::Test{

   public :
   virtual void SetUp(){
   }
   virtual void TearDown(){
   }
};

TEST_F(COLORSTATESET,set){
   std::vector<int> v1={4};
   std::vector<int> v2={4,5};
   int idx=StateSet::stateSetMatches(v1,v2);
   printf("idx=%d\r\n",idx);
}

TEST_F(COLORSTATESET,getColorForState){
    std::vector<int>state1={cdroid::internal::R::attr::state_pressed,cdroid::internal::R::attr::state_focused,-cdroid::internal::R::attr::state_hovered};
    std::vector<int>state2={cdroid::internal::R::attr::state_pressed,-cdroid::internal::R::attr::state_focused,cdroid::internal::R::attr::state_hovered};
    std::vector<int>state3={cdroid::internal::R::attr::state_pressed,cdroid::internal::R::attr::state_focused,cdroid::internal::R::attr::state_hovered};
    std::vector<int>state4={-cdroid::internal::R::attr::state_pressed,cdroid::internal::R::attr::state_focused,cdroid::internal::R::attr::state_hovered};

    std::vector<int>match1={cdroid::internal::R::attr::state_pressed,cdroid::internal::R::attr::state_hovered};
    std::vector<int>match2={cdroid::internal::R::attr::state_pressed,cdroid::internal::R::attr::state_hovered,cdroid::internal::R::attr::state_focused};
    std::vector<int>match3={cdroid::internal::R::attr::state_pressed,cdroid::internal::R::attr::state_focused};
    std::vector<int>match4={cdroid::internal::R::attr::state_pressed};
    std::vector<int>match5={cdroid::internal::R::attr::state_focused,cdroid::internal::R::attr::state_hovered};

    std::vector<int>colors={1111,2222,3333,4444};
    std::vector<std::vector<int>>states;
    std::vector<std::vector<int>>statesEmpty;
    states.push_back(state1);
    states.push_back(state2);
    states.push_back(state3);
    states.push_back(state4);

    ColorStateList cs(states,colors); 

    ASSERT_EQ(colors[0],cs.getColorForState(state1,0));
    ASSERT_EQ(colors[1],cs.getColorForState(state2,0));

    ASSERT_EQ(colors[1],cs.getColorForState(match1,0));//-FOCUSED don't caret,so matched item is colors[1]
    ASSERT_EQ(colors[2],cs.getColorForState(match2,0));
    ASSERT_EQ(colors[0],cs.getColorForState(match3,0));
    ASSERT_EQ(0,cs.getColorForState(match4,0));
    ASSERT_EQ(colors[3],cs.getColorForState(match5,0));

    ColorStateList cs0(statesEmpty,colors);
    ASSERT_EQ(0,cs0.getColorForState(match5,0));
}

