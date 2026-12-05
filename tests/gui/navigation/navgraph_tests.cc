/*********************************************************************************
 * NavGraph tests — port of androidx.navigation navigation-common NavGraphTest
 * (androidHostTest), the subset CDROID implements.
 *
 * Ported: addDestination (parent wiring + findNode), addDestinationWithoutId,
 * addDestinationWithSameId (child id == graph id), setStartDestinationWithSameId,
 * addDestinationsAsCollection, addReplacementDestination (same id replaces and
 * detaches the old child), addDestinationWithExistingParent, addAll (moves the
 * nodes), remove, clear, and iteration order via NavGraph::begin()/end().
 *
 * Skipped: the Kotlin java.util.Iterator contract tests (iteratorNoSuchElement,
 * iteratorRemove/doubleRemove — CDROID exposes a C++ range, not a mutable Java
 * iterator), equals/hashCode of graphs, and NavGraphNavigatorTest navigate()
 * (covered by NavController tests; the back stack lives on the controller).
 *
 * Like navcontroller_tests: everything is heap-allocated and leaked on purpose
 * (the test process exits); NavGraph owns its destinations.
 *********************************************************************************/
#include <gtest/gtest.h>
#include <navigation/navgraph.h>
#include <navigation/navdestination.h>
#include <navigation/simplenavigatorprovider.h>
#include "navtestnavigator.h"

using namespace cdroid;

namespace {
constexpr int FIRST_DESTINATION_ID = 1;
constexpr int SECOND_DESTINATION_ID = 2;

NavDestination* createFirstDestination(TestNavigator* nav) {
    NavDestination* d = nav->createDestination();
    d->setId(FIRST_DESTINATION_ID);
    return d;
}
NavDestination* createSecondDestination(TestNavigator* nav) {
    NavDestination* d = nav->createDestination();
    d->setId(SECOND_DESTINATION_ID);
    return d;
}
} // namespace

TEST(NavGraph, AddDestinationWithoutId) {
    TestNavigator nav;
    SimpleNavigatorProvider* provider = new SimpleNavigatorProvider();
    NavGraph graph(provider);
    NavDestination* destination = nav.createDestination(); // no id, no route
    EXPECT_THROW(graph.addDestination(destination), std::runtime_error);
    delete destination;  // hygiene: rejected by addDestination — still test-owned
    delete provider;     // hygiene
}

TEST(NavGraph, AddDestination) {
    TestNavigator nav;
    SimpleNavigatorProvider* provider1 = new SimpleNavigatorProvider();
    NavGraph* graph = new NavGraph(provider1);
    NavDestination* destination = createFirstDestination(&nav);
    graph->addDestination(destination);
    EXPECT_EQ(destination->getParent(), graph);
    EXPECT_EQ(graph->findNode(FIRST_DESTINATION_ID), destination);
    delete graph;   // hygiene
    delete provider1; // hygiene: NavGraph does not own the provider
}

TEST(NavGraph, AddDestinationWithSameId) {
    TestNavigator nav;
    SimpleNavigatorProvider* provider2 = new SimpleNavigatorProvider();
    NavGraph* graph = new NavGraph(provider2);
    graph->setId(FIRST_DESTINATION_ID);
    NavDestination* destination = createFirstDestination(&nav);
    // Adding a destination with the same id as its parent graph should fail.
    EXPECT_THROW(graph->addDestination(destination), std::runtime_error);
    delete destination;  // hygiene: rejected by addDestination — still test-owned
    delete graph;   // hygiene
    delete provider2; // hygiene: NavGraph does not own the provider
}

TEST(NavGraph, SetStartDestinationWithSameId) {
    TestNavigator nav;
    SimpleNavigatorProvider* provider3 = new SimpleNavigatorProvider();
    NavGraph* graph = new NavGraph(provider3);
    graph->setId(FIRST_DESTINATION_ID);
    // Setting a start destination with the same id as its parent graph should fail.
    EXPECT_THROW(graph->setStartDestination(FIRST_DESTINATION_ID), std::runtime_error);
    delete graph;   // hygiene
    delete provider3; // hygiene: NavGraph does not own the provider
}

TEST(NavGraph, AddDestinationsAsCollection) {
    TestNavigator nav;
    SimpleNavigatorProvider* provider4 = new SimpleNavigatorProvider();
    NavGraph* graph = new NavGraph(provider4);
    NavDestination* destination = createFirstDestination(&nav);
    NavDestination* secondDestination = createSecondDestination(&nav);
    graph->addDestinations({destination, secondDestination});

    EXPECT_EQ(destination->getParent(), graph);
    EXPECT_EQ(graph->findNode(FIRST_DESTINATION_ID), destination);
    EXPECT_EQ(secondDestination->getParent(), graph);
    EXPECT_EQ(graph->findNode(SECOND_DESTINATION_ID), secondDestination);
    delete graph;   // hygiene
    delete provider4; // hygiene: NavGraph does not own the provider
}

TEST(NavGraph, AddReplacementDestination) {
    TestNavigator nav;
    SimpleNavigatorProvider* provider5 = new SimpleNavigatorProvider();
    NavGraph* graph = new NavGraph(provider5);
    NavDestination* destination = createFirstDestination(&nav);
    graph->addDestination(destination);

    NavDestination* replacementDestination = nav.createDestination();
    replacementDestination->setId(FIRST_DESTINATION_ID);
    graph->addDestination(replacementDestination);

    EXPECT_EQ(destination->getParent(), nullptr);
    EXPECT_EQ(replacementDestination->getParent(), graph);
    EXPECT_EQ(graph->findNode(FIRST_DESTINATION_ID), replacementDestination);
    delete destination;  // hygiene: displaced by the same-id add — ownership back to the test
    delete graph;   // hygiene
    delete provider5; // hygiene: NavGraph does not own the provider
}

TEST(NavGraph, AddDestinationWithExistingParent) {
    TestNavigator nav;
    SimpleNavigatorProvider* provider6 = new SimpleNavigatorProvider();
    NavGraph* graph = new NavGraph(provider6);
    NavDestination* destination = createFirstDestination(&nav);
    graph->addDestination(destination);

    SimpleNavigatorProvider* provider7 = new SimpleNavigatorProvider();
    NavGraph* other = new NavGraph(provider7);
    EXPECT_THROW(other->addDestination(destination), std::runtime_error);
    delete graph;   // hygiene
    delete provider6; // hygiene: NavGraph does not own the provider
    delete other;   // hygiene
    delete provider7; // hygiene: NavGraph does not own the provider
}

TEST(NavGraph, AddAll) {
    TestNavigator nav;
    SimpleNavigatorProvider* provider8 = new SimpleNavigatorProvider();
    NavGraph* other = new NavGraph(provider8);
    NavDestination* destination = createFirstDestination(&nav);
    other->addDestination(destination);

    SimpleNavigatorProvider* provider9 = new SimpleNavigatorProvider();
    NavGraph* graph = new NavGraph(provider9);
    graph->addAll(other);

    EXPECT_EQ(destination->getParent(), graph);
    EXPECT_EQ(graph->findNode(FIRST_DESTINATION_ID), destination);
    EXPECT_EQ(other->findNode(FIRST_DESTINATION_ID), nullptr);
    delete other;   // hygiene
    delete provider8; // hygiene: NavGraph does not own the provider
    delete graph;   // hygiene
    delete provider9; // hygiene: NavGraph does not own the provider
}

TEST(NavGraph, RemoveDestination) {
    TestNavigator nav;
    SimpleNavigatorProvider* provider10 = new SimpleNavigatorProvider();
    NavGraph* graph = new NavGraph(provider10);
    NavDestination* destination = createFirstDestination(&nav);
    graph->addDestination(destination);

    graph->remove(destination);

    EXPECT_EQ(destination->getParent(), nullptr);
    EXPECT_EQ(graph->findNode(FIRST_DESTINATION_ID), nullptr);
    delete destination;  // hygiene: removed — ownership back to the test
    delete graph;   // hygiene
    delete provider10; // hygiene: NavGraph does not own the provider
}

TEST(NavGraph, Clear) {
    TestNavigator nav;
    SimpleNavigatorProvider* provider11 = new SimpleNavigatorProvider();
    NavGraph* graph = new NavGraph(provider11);
    NavDestination* destination = createFirstDestination(&nav);
    NavDestination* secondDestination = createSecondDestination(&nav);
    graph->addDestination(destination);
    graph->addDestination(secondDestination);

    graph->clear();
    EXPECT_EQ(destination->getParent(), nullptr);
    EXPECT_EQ(graph->findNode(FIRST_DESTINATION_ID), nullptr);
    EXPECT_EQ(secondDestination->getParent(), nullptr);
    EXPECT_EQ(graph->findNode(SECOND_DESTINATION_ID), nullptr);
    delete destination;      // hygiene: clear() detaches — ownership back to the test
    delete secondDestination; // hygiene: clear() detaches — ownership back to the test
    delete graph;   // hygiene
    delete provider11; // hygiene: NavGraph does not own the provider
}

TEST(NavGraph, IterateDestinationsInOrder) {
    TestNavigator nav;
    SimpleNavigatorProvider* provider12 = new SimpleNavigatorProvider();
    NavGraph* graph = new NavGraph(provider12);
    NavDestination* destination = createFirstDestination(&nav);
    NavDestination* secondDestination = createSecondDestination(&nav);
    graph->addDestination(destination);
    graph->addDestination(secondDestination);

    std::vector<NavDestination*> visited;
    for(auto it = graph->begin(); it != graph->end(); ++it)
        visited.push_back((*it).second);
    ASSERT_EQ(visited.size(), 2u);
    // SparseArray keeps ascending id order: FIRST then SECOND.
    EXPECT_EQ(visited[0], destination);
    EXPECT_EQ(visited[1], secondDestination);
    delete graph;   // hygiene
    delete provider12; // hygiene: NavGraph does not own the provider
}
