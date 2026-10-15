// Port of AOSP CTS android.gesture library tests (android-16 tree):
//   GesturePointTest, GestureStrokeTest, GestureStoreTest, GestureLibraryTest
// plus the CTS helpers they lean on: GestureStorageTester /
// GestureStorageAccessor (the GestureStore/GestureLibrary shared surface),
// LineGestureStrokeHelper and GestureComparator.
//
// C++ adaptations (all assert values still trace to the CTS originals):
//  - GestureStorageTester is an abstract TestCase in Java; gtest cannot
//    inherit TEST_Fs, so it becomes a fixture base whose shared bodies
//    (sharedGetGestureEntries etc.) are invoked once per fixture.
//  - The CTS tester shares ONE GestureStroke between mLineGesture and
//    mAnotherGesture (Java reference semantics); cdroid::Gesture owns and
//    deletes its strokes, so each gesture gets its own content-identical
//    stroke instead (GestureComparator only compares stroke contents).
//  - AOSP GestureStore.getGestures() returns null for a missing entry; the
//    port returns an empty vector — the assertNull legs assert .empty().
//  - android.graphics.Path#isEmpty() is not ported; pathIsEmpty() below
//    reads the cairo path elements (a lone move_to counts as non-empty,
//    matching Skia's verb-count semantics the tap case relies on).
//  - cdroid::RectF is (left, top, width, height) with bottom()/right() as
//    methods, so the CTS bounds.left/bottom field asserts map onto those.
//  - Ownership: GestureStore (and thus GestureLibrary) owns the Gesture*
//    handed to addGesture — removeGesture/removeEntry delete the gestures
//    they drop and ~GestureStore frees the rest (AOSP relies on GC there).
//    The fixture ledger therefore frees ONLY the gestures it never handed
//    to the store; everything else is freed by the framework exactly once.
//
// Round-trip fidelity note: GestureIOHelper::readLong used to OR byte 6
// twice and never read byte 7 (gesturestore.cc:316-321), clobbering every
// roundtripped gesture ID 0x20242024+n into a constant 0x20242020. Fixed
// alongside this batch (last OR term is u8[7] now), so SaveLoadOutputStream
// round-trips ID, entries, style and sequence exactly and runs green. Were
// readLong ever to regress, its first failing assert would be the getID
// equality at the top of assertGesturesEquals.
//
// Ledger note (resolved 2026-10-15): GetPath_line / ToPath_line /
// ToPath_boundedLine below were DISABLED by the earlier batch because cdroid
// Path::computeBounds used cairo stroke extents (default line width 2)
// instead of Android's control-point bounds — the degenerate 45-degree
// diagonal came out (-0.707,-0.707)-(10.707,10.707) instead of
// (0,0)-(10,10). computeBounds now returns android-36 control-point bounds
// (Path.java:306/318) and the three cases are revived; GestureCts
// ToPath/ToPathPath in gesture_cts_tests.cc turn green on the same fix.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <gesture/gesture.h>
#include <gesture/gesturelibrary.h>
#include <gesture/gesturelibraries.h>
#include <gesture/gesturepoint.h>
#include <gesture/gesturestore.h>
#include <gesture/gesturestroke.h>
#include <gesture/orientedboundingbox.h>
#include <cairomm/path.h>
#include <guienvironment.h>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <vector>

using namespace cdroid;

namespace {

const std::string kTestGestureName = "cts-test-gesture";  // CTS TEST_GESTURE_NAME

template <typename T>
bool contains(const std::vector<T>& list, const T& value) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

// android.graphics.Path#isEmpty() — not ported (framework gap). A path is
// empty when cairo reports no path elements at all.
bool pathIsEmpty(const cdroid::Path& path) {
    Cairo::Path copy(path.copy_path(), /*take_ownership=*/true);
    return copy.cobj()->num_data == 0;
}

// ---- CTS LineGestureStrokeHelper -------------------------------------------

// Point constants for the 45-degree line gesture (identical x/y coordinates).
constexpr float LINE_START_POINT = 0.f;
constexpr int START_TIMESTAMP = 0;
constexpr float LINE_END_POINT = 20.f;
constexpr float LINE_MIDWAY_POINT = LINE_END_POINT / 2;    // 10
constexpr float LINE_QUARTER_POINT = LINE_MIDWAY_POINT / 2;  // 5
constexpr int END_TIMESTAMP = 1;
constexpr float LINE_ANGLE = 45.f;

struct LineGestureStrokeHelper {
    // Creates a straight line stroke from LINE_START_POINT to LINE_END_POINT.
    static GestureStroke* createLineGesture() {
        return createGestureStroke({GesturePoint(LINE_START_POINT, LINE_START_POINT, START_TIMESTAMP),
                                    GesturePoint(LINE_END_POINT, LINE_END_POINT, END_TIMESTAMP)});
    }

    // Caller-owned stroke (AOSP: garbage collected).
    static GestureStroke* createGestureStroke(std::vector<GesturePoint> points) {
        return new GestureStroke(points);
    }

    // Expected bounds of a path derived from createLineGesture(): a square
    // box starting at LINE_START_POINT bounded by LINE_MIDWAY_POINT.
    static void assertLineBoundingBox(cdroid::Path& linePath) {
        ASSERT_FALSE(pathIsEmpty(linePath));
        RectF bounds;
        linePath.computeBounds(bounds, true);
        EXPECT_FLOAT_EQ(LINE_MIDWAY_POINT, bounds.bottom());
        EXPECT_FLOAT_EQ(LINE_START_POINT, bounds.left);
        EXPECT_FLOAT_EQ(LINE_MIDWAY_POINT, bounds.right());
        EXPECT_FLOAT_EQ(LINE_START_POINT, bounds.top);
    }

    // Expected stroke bounds: a square box starting at LINE_START_POINT
    // bounded by LINE_END_POINT.
    static void assertLineBoundingBox(const RectF& bounds) {
        EXPECT_FLOAT_EQ(LINE_END_POINT, bounds.bottom());
        EXPECT_FLOAT_EQ(LINE_START_POINT, bounds.left);
        EXPECT_FLOAT_EQ(LINE_END_POINT, bounds.right());
        EXPECT_FLOAT_EQ(LINE_START_POINT, bounds.top);
    }
};

// ---- CTS GestureComparator ---------------------------------------------------

// Asserts two gestures are approximately equal: same ID, same stroke count,
// and per stroke (in order) the same length and the same point array.
void assertGesturesEquals(const Gesture& expectedGesture, const Gesture& observedGesture) {
    ASSERT_EQ(expectedGesture.getID(), observedGesture.getID());
    ASSERT_EQ(expectedGesture.getStrokesCount(), observedGesture.getStrokesCount());
    for (int i = 0; i < expectedGesture.getStrokesCount(); i++) {
        const GestureStroke* expectedStroke = expectedGesture.getStrokes().at(i);
        const GestureStroke* observedStroke = observedGesture.getStrokes().at(i);
        ASSERT_FLOAT_EQ(expectedStroke->length, observedStroke->length);
        ASSERT_EQ(expectedStroke->points, observedStroke->points);
    }
}

// ---- CTS GestureStorageAccessor ----------------------------------------------

// The API existing in both GestureStore and GestureLibrary, so the storage
// tests can be shared between the two fixtures.
struct GestureStorageAccessor {
    virtual ~GestureStorageAccessor() = default;
    virtual void addGesture(const std::string& entryName, Gesture* gesture) = 0;
    virtual std::vector<std::string> getGestureEntries() = 0;
    virtual std::vector<Gesture*> getGestures(const std::string& entryName) = 0;
    virtual int getOrientationStyle() = 0;
    virtual int getSequenceType() = 0;
    virtual std::vector<Prediction> recognize(const Gesture& gesture) = 0;
    virtual void removeEntry(const std::string& entryName) = 0;
    virtual void removeGesture(const std::string& entryName, Gesture* gesture) = 0;
    virtual void setOrientationStyle(int style) = 0;
    virtual void setSequenceType(int type) = 0;
};

struct GestureStoreFacade : GestureStorageAccessor {
    explicit GestureStoreFacade(GestureStore& store) : mStore(store) {}
    void addGesture(const std::string& entryName, Gesture* gesture) override {
        mStore.addGesture(entryName, gesture);
    }
    std::vector<std::string> getGestureEntries() override { return mStore.getGestureEntries(); }
    std::vector<Gesture*> getGestures(const std::string& entryName) override {
        return mStore.getGestures(entryName);
    }
    int getOrientationStyle() override { return mStore.getOrientationStyle(); }
    int getSequenceType() override { return mStore.getSequenceType(); }
    std::vector<Prediction> recognize(const Gesture& gesture) override {
        return mStore.recognize(gesture);
    }
    void removeEntry(const std::string& entryName) override { mStore.removeEntry(entryName); }
    void removeGesture(const std::string& entryName, Gesture* gesture) override {
        mStore.removeGesture(entryName, gesture);
    }
    void setOrientationStyle(int style) override { mStore.setOrientationStyle(style); }
    void setSequenceType(int type) override { mStore.setSequenceType(type); }
private:
    GestureStore& mStore;
};

struct GestureLibraryFacade : GestureStorageAccessor {
    explicit GestureLibraryFacade(GestureLibrary& library) : mLibrary(library) {}
    void addGesture(const std::string& entryName, Gesture* gesture) override {
        mLibrary.addGesture(entryName, gesture);
    }
    std::vector<std::string> getGestureEntries() override { return mLibrary.getGestureEntries(); }
    std::vector<Gesture*> getGestures(const std::string& entryName) override {
        return mLibrary.getGestures(entryName);
    }
    int getOrientationStyle() override { return mLibrary.getOrientationStyle(); }
    int getSequenceType() override { return mLibrary.getSequenceType(); }
    std::vector<Prediction> recognize(const Gesture& gesture) override {
        return mLibrary.recognize(gesture);
    }
    void removeEntry(const std::string& entryName) override { mLibrary.removeEntry(entryName); }
    void removeGesture(const std::string& entryName, Gesture* gesture) override {
        mLibrary.removeGesture(entryName, gesture);
    }
    void setOrientationStyle(int style) override { mLibrary.setOrientationStyle(style); }
    void setSequenceType(int type) override { mLibrary.setSequenceType(type); }
private:
    GestureLibrary& mLibrary;
};

// ---- CTS GestureStorageTester -------------------------------------------------

// Shared test bodies for the GestureStore/GestureLibrary APIs; run by both
// GestureStoreCts and GestureLibraryCts.
class GestureStorageTester : public testing::Test {
protected:
    void SetUp() override {
        createFixture();
        // CTS reuses one stroke for both gestures; see file header — each
        // gesture owns its own content-identical stroke here.
        mLineGesture = newGestureWithLineStroke();
        mAnotherGesture = newGestureWithLineStroke();
    }

    void TearDown() override {
        // Ownership ledger for the port's store semantics (gesturestore.cc):
        // addGesture hands ownership to the store, removeGesture/removeEntry
        // delete the gestures they drop, and ~GestureStore frees the rest —
        // so free ONLY the gestures never handed over; everything else is
        // freed by the framework exactly once.
        for (Gesture* gesture : mGestures) {
            if (!contains(mAddedToStore, gesture)) delete gesture;
        }
        mGestures.clear();
        mFixture.reset();
        pumpFor(50);
    }

    virtual void createFixture() = 0;

    Gesture* newGestureWithLineStroke() {
        Gesture* gesture = new Gesture();
        gesture->addStroke(LineGestureStrokeHelper::createLineGesture());
        mGestures.push_back(gesture);
        return gesture;
    }

    // addGesture through the fixture, recording the ownership handover for
    // the ledger above (from here on the store — a bare GestureStore or the
    // one inside a GestureLibrary — frees the gesture).
    void fixtureAddGesture(const std::string& entryName, Gesture* gesture) {
        mFixture->addGesture(entryName, gesture);
        mAddedToStore.push_back(gesture);
    }

    // CTS testGetGestureEntries: an added gesture appears in the entries.
    void sharedGetGestureEntries() {
        ASSERT_EQ(0u, mFixture->getGestureEntries().size());
        fixtureAddGesture(kTestGestureName, mLineGesture);
        ASSERT_EQ(1u, mFixture->getGestureEntries().size());
        ASSERT_TRUE(contains(mFixture->getGestureEntries(), kTestGestureName));
    }

    // CTS testRecognize: an added line gesture is recognized as its entry.
    void sharedRecognize() {
        fixtureAddGesture(kTestGestureName, mLineGesture);
        Gesture newLineGesture;
        newLineGesture.addStroke(LineGestureStrokeHelper::createLineGesture());
        const std::vector<Prediction> predictions = mFixture->recognize(newLineGesture);
        ASSERT_EQ(1u, predictions.size());
        ASSERT_EQ(kTestGestureName, predictions[0].name);
    }

    // CTS testRemoveGesture: removed gesture is gone; removing the last
    // gesture removes the entry itself.
    void sharedRemoveGesture() {
        fixtureAddGesture(kTestGestureName, mLineGesture);
        fixtureAddGesture(kTestGestureName, mAnotherGesture);
        mFixture->removeGesture(kTestGestureName, mAnotherGesture);
        ASSERT_FALSE(contains(mFixture->getGestures(kTestGestureName), mAnotherGesture));

        mFixture->removeGesture(kTestGestureName, mLineGesture);
        ASSERT_FALSE(contains(mFixture->getGestureEntries(), kTestGestureName));
    }

    // CTS testRemoveEntry. The trailing assertNull(getGestures()) maps to
    // an empty vector in the port (see file header).
    void sharedRemoveEntry() {
        fixtureAddGesture(kTestGestureName, mLineGesture);
        fixtureAddGesture(kTestGestureName, mAnotherGesture);
        mFixture->removeEntry(kTestGestureName);
        ASSERT_FALSE(contains(mFixture->getGestureEntries(), kTestGestureName));
        ASSERT_TRUE(mFixture->getGestures(kTestGestureName).empty());
    }

    // CTS testGetGestures: null (here: empty) for a nonexistent entry, the
    // added gesture otherwise.
    void sharedGetGestures() {
        ASSERT_TRUE(mFixture->getGestures(kTestGestureName).empty());
        fixtureAddGesture(kTestGestureName, mLineGesture);
        ASSERT_TRUE(contains(mFixture->getGestures(kTestGestureName), mLineGesture));
    }

    Gesture* mLineGesture = nullptr;
    Gesture* mAnotherGesture = nullptr;
    std::unique_ptr<GestureStorageAccessor> mFixture;

private:
    // Gestures handed to the fixture's store (freed by the framework).
    std::vector<Gesture*> mAddedToStore;
    std::vector<Gesture*> mGestures;
};

// ---- GesturePointTest ---------------------------------------------------------

// CTS testGesturePointConstructor: member variables are set by the ctor.
TEST(GesturePointCts, GesturePointConstructor) {
    const float expectedX = 1.1f;
    const float expectedY = 1.1f;
    const int64_t expectedTimestamp = 1;
    GesturePoint point(expectedX, expectedY, expectedTimestamp);
    ASSERT_FLOAT_EQ(expectedX, point.x);
    ASSERT_FLOAT_EQ(expectedY, point.y);
    ASSERT_EQ(expectedTimestamp, point.timestamp);
}

// ---- GestureStrokeTest --------------------------------------------------------

// CTS testGetPath_empty: no points -> null path (null path currently returned).
TEST(GestureStrokeCts, GetPath_empty) {
    std::unique_ptr<GestureStroke> emptyStroke(LineGestureStrokeHelper::createGestureStroke({}));
    ASSERT_EQ(nullptr, emptyStroke->getPath());
}

// CTS testGetPath_singlePoint: a single point is considered a tap and its
// path is not empty.
TEST(GestureStrokeCts, GetPath_singlePoint) {
    std::unique_ptr<GestureStroke> stroke(
            LineGestureStrokeHelper::createGestureStroke({GesturePoint(0.f, 0.f, 0)}));
    cdroid::Path* path = stroke->getPath();
    ASSERT_NE(nullptr, path);
    ASSERT_FALSE(pathIsEmpty(*path));
}

// CTS testGetPath_line.
// REVIVED 2026-10-15: Path::computeBounds now returns android-36
// control-point bounds (Path.java:306/318) instead of cairo stroke
// extents - the ~sqrt(2)/2 dilation margin (10.707 vs 10) is gone.
TEST(GestureStrokeCts, GetPath_line) {
    std::unique_ptr<GestureStroke> lineStroke(LineGestureStrokeHelper::createLineGesture());
    // getPath() returns the stroke's cached path — stroke-owned, never freed here.
    cdroid::Path* linePath = lineStroke->getPath();
    LineGestureStrokeHelper::assertLineBoundingBox(*linePath);
}

// CTS testToPath_line: toPath bounds exceeding the expected path give the
// same bounds as getPath.

// REVIVED with GetPath_line (computeBounds control-point semantics).
TEST(GestureStrokeCts, ToPath_line) {
    std::unique_ptr<GestureStroke> lineStroke(LineGestureStrokeHelper::createLineGesture());
    // toPath allocates a fresh path — caller-owned (AOSP news a Path too).
    std::unique_ptr<cdroid::Path> linePath(
            lineStroke->toPath(LINE_END_POINT, LINE_END_POINT, 2));
    LineGestureStrokeHelper::assertLineBoundingBox(*linePath);
}

// CTS testToPath_boundedLine: bounding the path by the midpoint truncates it
// to a square box from LINE_START_POINT bounded by LINE_QUARTER_POINT.

// REVIVED with GetPath_line (computeBounds control-point semantics).
TEST(GestureStrokeCts, ToPath_boundedLine) {
    std::unique_ptr<GestureStroke> lineStroke(LineGestureStrokeHelper::createLineGesture());
    std::unique_ptr<cdroid::Path> linePath(
            lineStroke->toPath(LINE_MIDWAY_POINT, LINE_MIDWAY_POINT, 2));
    RectF bounds;
    linePath->computeBounds(bounds, true);
    EXPECT_FLOAT_EQ(LINE_QUARTER_POINT, bounds.bottom());
    EXPECT_FLOAT_EQ(LINE_START_POINT, bounds.left);
    EXPECT_FLOAT_EQ(LINE_QUARTER_POINT, bounds.right());
    EXPECT_FLOAT_EQ(LINE_START_POINT, bounds.top);
}

// CTS testComputeOrientedBoundingBox: center at (MIDWAY, MIDWAY) with a
// 45-degree orientation. computeOrientedBoundingBox() returns a caller-owned box.
TEST(GestureStrokeCts, ComputeOrientedBoundingBox) {
    std::unique_ptr<GestureStroke> line(LineGestureStrokeHelper::createLineGesture());
    std::unique_ptr<OrientedBoundingBox> box(line->computeOrientedBoundingBox());
    EXPECT_FLOAT_EQ(LINE_MIDWAY_POINT, box->centerX);
    EXPECT_FLOAT_EQ(LINE_MIDWAY_POINT, box->centerY);
    EXPECT_FLOAT_EQ(LINE_ANGLE, box->orientation);
}

// CTS testBoundingBox_line: GestureStroke#boundingBox of the line gesture.
TEST(GestureStrokeCts, BoundingBox_line) {
    std::unique_ptr<GestureStroke> line(LineGestureStrokeHelper::createLineGesture());
    LineGestureStrokeHelper::assertLineBoundingBox(line->boundingBox);
}

// ---- GestureStoreTest ---------------------------------------------------------

class GestureStoreCts : public GestureStorageTester {
protected:
    void createFixture() override {
        mFixture.reset(new GestureStoreFacade(mGestureStore));
    }
    GestureStore mGestureStore;
};

// Shared GestureStorageTester cases.
TEST_F(GestureStoreCts, GetGestureEntries) { sharedGetGestureEntries(); }
TEST_F(GestureStoreCts, Recognize) { sharedRecognize(); }
TEST_F(GestureStoreCts, RemoveGesture) { sharedRemoveGesture(); }
TEST_F(GestureStoreCts, RemoveEntry) { sharedRemoveEntry(); }
TEST_F(GestureStoreCts, GetGestures) { sharedGetGestures(); }

// CTS testHasChanged_add: adding a gesture flags a change.
TEST_F(GestureStoreCts, HasChanged_add) {
    ASSERT_FALSE(mGestureStore.hasChanged());
    // CTS calls mGestureStore.addGesture directly; fixtureAddGesture forwards
    // through the facade to the same store and records the ownership handover.
    fixtureAddGesture(kTestGestureName, mLineGesture);
    ASSERT_TRUE(mGestureStore.hasChanged());
}

// CTS testHasChanged_removeGesture: removing a gesture flags a change
// (saving cleared the flag first).
TEST_F(GestureStoreCts, HasChanged_removeGesture) {
    fixtureAddGesture(kTestGestureName, mLineGesture);
    std::ostringstream outStream;  // CTS ByteArrayOutputStream
    mGestureStore.save(outStream);
    ASSERT_FALSE(mGestureStore.hasChanged());
    mGestureStore.removeGesture(kTestGestureName, mLineGesture);
    ASSERT_TRUE(mGestureStore.hasChanged());
}

// CTS testHasChanged_removeEntry: removing an entry flags a change.
TEST_F(GestureStoreCts, HasChanged_removeEntry) {
    fixtureAddGesture(kTestGestureName, mLineGesture);
    std::ostringstream outStream;
    mGestureStore.save(outStream);
    ASSERT_FALSE(mGestureStore.hasChanged());
    mGestureStore.removeEntry(kTestGestureName);
    ASSERT_TRUE(mGestureStore.hasChanged());
}

// CTS testSaveLoadOutputStream: store -> stream -> load roundtrip keeps the
// style/sequence, the entries and the gesture contents — including the
// gesture ID. Round-trip history: GestureIOHelper::readLong used to OR byte
// 6 twice and never read byte 7 (src/gui/gesture/gesturestore.cc:316-321),
// loading the saved ID 0x20242024+n back as a constant 0x20242020 and
// failing the CTS getID equality (assertGesturesEquals' first assert) while
// entries/style/sequence passed. The byte-7 OR term was fixed alongside
// this batch (AOSP parity: DataOutputStream.writeLong /
// DataInputStream.readLong behind android-36 GestureStore.java:225 save /
// :274 load / :306 readFormatV1), so the roundtrip now passes end to end.
TEST_F(GestureStoreCts, SaveLoadOutputStream) {
    fixtureAddGesture(kTestGestureName, mLineGesture);
    std::ostringstream outStream;
    mGestureStore.save(outStream);

    std::istringstream inStream(outStream.str());  // CTS ByteArrayInputStream
    GestureStore loadStore;
    loadStore.load(inStream);
    ASSERT_EQ(mGestureStore.getOrientationStyle(), loadStore.getOrientationStyle());
    ASSERT_EQ(mGestureStore.getSequenceType(), loadStore.getSequenceType());
    ASSERT_EQ(mGestureStore.getGestureEntries(), loadStore.getGestureEntries());
    Gesture* loadedGesture = loadStore.getGestures(kTestGestureName).at(0);
    assertGesturesEquals(*mLineGesture, *loadedGesture);
}

// ---- GestureLibraryTest -------------------------------------------------------

// CTS GestureLibraryStub: load()/save() are unsupported on the stub.
class GestureLibraryStub : public GestureLibrary {
public:
    bool load() override { throw std::runtime_error("UnsupportedOperationException"); }
    bool save() override { throw std::runtime_error("UnsupportedOperationException"); }
};

class GestureLibraryCts : public GestureStorageTester {
protected:
    void createFixture() override {
        if (mLibrary == nullptr) mLibrary = new GestureLibraryStub();
        mFixture.reset(new GestureLibraryFacade(*mLibrary));
    }

    void TearDown() override {
        GestureStorageTester::TearDown();  // store-owned gestures freed with it
        delete mLibrary;
        mLibrary = nullptr;
    }

    GestureLibrary* mLibrary = nullptr;
};

// Shared GestureStorageTester cases.
TEST_F(GestureLibraryCts, GetGestureEntries) { sharedGetGestureEntries(); }
TEST_F(GestureLibraryCts, Recognize) { sharedRecognize(); }
TEST_F(GestureLibraryCts, RemoveGesture) { sharedRemoveGesture(); }
TEST_F(GestureLibraryCts, RemoveEntry) { sharedRemoveEntry(); }
TEST_F(GestureLibraryCts, GetGestures) { sharedGetGestures(); }

// CTS testIsReadOnly: default is false.
TEST_F(GestureLibraryCts, IsReadOnly) {
    ASSERT_FALSE(mLibrary->isReadOnly());
}

// Port-surface addition (no CTS original; requested for this port): AOSP's
// GestureLibraries.FileGestureLibrary defaults mReadOnly=false, so a
// fromFile() library is writable too (GestureLibraries.java). Constructing
// touches no file — load()/save() do.
TEST_F(GestureLibraryCts, IsReadOnlyFromFile) {
    std::unique_ptr<GestureLibrary> fileLibrary(
            GestureLibraries::fromFile("/tmp/gesturelibrary_cts_isreadonly"));
    ASSERT_FALSE(fileLibrary->isReadOnly());
}

}  // namespace
