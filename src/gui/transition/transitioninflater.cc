/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * (LGPL 2.1+) — ported from android-36 android.transition.TransitionInflater.
 *********************************************************************************/
#include <transition/transitioninflater.h>

#include <cstdlib>
#include <stdexcept>

#include <core/xmlpullparser.h>
#include <porting/cdlog.h>
#include <view/viewgroup.h>

#include <transition/arcmotion.h>
#include <transition/autotransition.h>
#include <transition/changebounds.h>
#include <transition/changeclipbounds.h>
#include <transition/changetransform.h>
#include <transition/changeimagetransform.h>
#include <transition/changescroll.h>
#include <transition/crossfade.h>
#include <transition/explode.h>
#include <transition/fade.h>
#include <transition/patternpathmotion.h>
#include <transition/recolor.h>
#include <transition/scene.h>
#include <transition/slide.h>
#include <transition/transitionmanager.h>
#include <transition/transitionset.h>
#include <content/typedarray.h>
#include <widget/framework_styleable.h>

namespace cdroid {

TransitionInflater* TransitionInflater::from(Context* context) {
    return new TransitionInflater(context);
}

Transition* TransitionInflater::inflateTransition(int resourceId) {
    auto parser = mContext->getResources().getXml(resourceId);
    return createTransitionFromXml(*parser, nullptr);
}

TransitionManager* TransitionInflater::inflateTransitionManager(int resourceId, ViewGroup* sceneRoot) {
    auto parser = mContext->getResources().getXml(resourceId);
    return createTransitionManagerFromXml(*parser, sceneRoot);
}

Transition* TransitionInflater::createTransitionFromXml(XmlPullParser& parser, Transition* parent) {
    Transition* transition = nullptr;
    int type;
    int depth = parser.getDepth();
    TransitionSet* transitionSet = dynamic_cast<TransitionSet*>(parent);

    while (((type = parser.next()) != XmlPullParser::END_TAG || parser.getDepth() > depth)
            && type != XmlPullParser::END_DOCUMENT) {
        if (type != XmlPullParser::START_TAG) {
            continue;
        }
        std::string name = parser.getName();
        if (name == "fade") {
            transition = new Fade(mContext, &parser);
        } else if (name == "changeBounds") {
            transition = new ChangeBounds(mContext, &parser);
        } else if (name == "slide") {
            transition = new Slide(mContext, &parser);
        } else if (name == "explode") {
            transition = new Explode(mContext, &parser);
        } else if (name == "changeImageTransform") {
            transition = new ChangeImageTransform(mContext, &parser);
        } else if (name == "changeClipBounds") {
            transition = new ChangeClipBounds(mContext, &parser);
        } else if (name == "autoTransition") {
            transition = new AutoTransition(mContext, &parser);
        } else if (name == "recolor") {
            transition = new Recolor(mContext, &parser);
        } else if (name == "changeTransform") {
            transition = new ChangeTransform(mContext, &parser);
        } else if (name == "changeScroll") {
            transition = new ChangeScroll(mContext, &parser);
        } else if (name == "transitionSet") {
            transition = new TransitionSet(mContext, &parser);
        } else if (name == "transition") {
            // android: createCustom(attrs, Transition.class, "transition") via
            // reflection; the no-reflection stand-in is the ClassLoader registry
            // (same shape as LayoutInflater's widget table). Upstream keys the
            // FQCN from the "class" attribute; a bare class name folds to the
            // android.transition package (RecyclerView::getFullClassName idiom).
            const std::string className = parser.getAttributeValue("", "class");
            if (className.empty()) {
                throw std::runtime_error("transition tag must have a 'class' attribute");
            }
            auto& registry = ClassLoader<Transition, Context*, AttributeSet*>::instance();
            registry.setPackagePrefix("android.transition.");
            Transition* custom = registry.createRaw(className, mContext, &parser);
            if (custom == nullptr) {
                throw std::runtime_error("Could not instantiate Transition class "
                        + className + " (not registered? use REGISTER_TRANSITION)");
            }
            transition = custom;
        } else if (name == "targets") {
            getTargetIds(parser, parent);
            continue;
        } else if (name == "arcMotion") {
            if (parent != nullptr) {
                parent->setPathMotion(new ArcMotion(mContext, &parser));
            }   // else: borrowed-root contract (pathMotion branch) — never leak
            continue;
        } else if (name == "pathMotion") {
            // android: createCustom(attrs, PathMotion.class, "pathMotion")
            const std::string className = parser.getAttributeValue("", "class");
            if (className.empty()) {
                throw std::runtime_error("pathMotion tag must have a 'class' attribute");
            }
            auto& registry = ClassLoader<PathMotion, Context*, AttributeSet*>::instance();
            registry.setPackagePrefix("android.transition.");
            PathMotion* custom = registry.createRaw(className, mContext, &parser);
            if (custom == nullptr) {
                throw std::runtime_error("Could not instantiate PathMotion class "
                        + className + " (not registered? use REGISTER_PATHMOTION)");
            }
            if (parent != nullptr) {
                parent->setPathMotion(custom);
            } else {
                delete custom;
            }
            continue;
        } else if (name == "patternPathMotion") {
            if (parent != nullptr) {
                parent->setPathMotion(new PatternPathMotion(mContext, &parser));
            }   // else: borrowed-root contract (pathMotion branch) — never leak
            continue;
        } else {
            throw std::runtime_error("Unknown scene name: " + name);
        }
        if (transition != nullptr) {
            createTransitionFromXml(parser, transition); // recurse into children (empty tags return null)
            if (transitionSet != nullptr) {
                transitionSet->addTransition(transition);
                transition = nullptr;
            } else if (parent != nullptr) {
                throw std::runtime_error("Could not add transition to another transition.");
            }
        }
    }
    return transition;
}

void TransitionInflater::getTargetIds(XmlPullParser& parser, Transition* transition) {
    int type;
    int depth = parser.getDepth();
    while (((type = parser.next()) != XmlPullParser::END_TAG || parser.getDepth() > depth)
            && type != XmlPullParser::END_DOCUMENT) {
        if (type != XmlPullParser::START_TAG) {
            continue;
        }
        std::string name = parser.getName();
        if (name == "target") {
            auto a = mContext->obtainStyledAttributes(&parser,
                    internal::R::styleable::TransitionTarget);
            int id = a->getResourceId(internal::R::styleable::TransitionTarget_targetId, 0);
            std::string transitionName;
            if (id != 0) {
                transition->addTarget(id);
            } else if ((id = a->getResourceId(
                    internal::R::styleable::TransitionTarget_excludeId, 0)) != 0) {
                transition->excludeTarget(id, true);
            } else if (!(transitionName = a->getString(
                    internal::R::styleable::TransitionTarget_targetName)).empty()) {
                transition->addTarget(transitionName);
            } else if (!(transitionName = a->getString(
                    internal::R::styleable::TransitionTarget_excludeName)).empty()) {
                transition->excludeTarget(transitionName, true);
            } else {
                // excludeClass/targetClass need Class/reflection — CDROID has no reflection.
                std::string className = a->getString(
                        internal::R::styleable::TransitionTarget_excludeClass);
                if (!className.empty()) {
                    LOGW("TransitionInflater: excludeClass '%s' not supported (no reflection)",
                         className.c_str());
                } else if (!(className = a->getString(
                        internal::R::styleable::TransitionTarget_targetClass)).empty()) {
                    LOGW("TransitionInflater: targetClass '%s' not supported (no reflection)",
                         className.c_str());
                }
            }
        } else {
            throw std::runtime_error("Unknown scene name: " + name);
        }
    }
}

TransitionManager* TransitionInflater::createTransitionManagerFromXml(XmlPullParser& parser, ViewGroup* sceneRoot) {
    int type;
    int depth = parser.getDepth();
    TransitionManager* transitionManager = nullptr;
    while (((type = parser.next()) != XmlPullParser::END_TAG || parser.getDepth() > depth)
            && type != XmlPullParser::END_DOCUMENT) {
        if (type != XmlPullParser::START_TAG) {
            continue;
        }
        std::string name = parser.getName();
        if (name == "transitionManager") {
            transitionManager = new TransitionManager();
        } else if (name == "transition" && transitionManager != nullptr) {
            loadTransition(parser, sceneRoot, transitionManager);
        } else {
            throw std::runtime_error("Unknown scene name: " + name);
        }
    }
    return transitionManager;
}

void TransitionInflater::loadTransition(const AttributeSet& attrs, ViewGroup* sceneRoot, TransitionManager* tm) {
    auto a = mContext->obtainStyledAttributes(&attrs, internal::R::styleable::TransitionManager);
    const int transitionId = a->getResourceId(internal::R::styleable::TransitionManager_transition, -1);
    const int fromId = a->getResourceId(internal::R::styleable::TransitionManager_fromScene, -1);
    const int toId = a->getResourceId(internal::R::styleable::TransitionManager_toScene, -1);
    if (transitionId >= 0 && toId >= 0) {
        Transition* transition = inflateTransition(transitionId);
        if (transition != nullptr) {
            /* AOSP TransitionInflater.java:327-340: both scenes come from the
             * getSceneForLayout FACTORY (the root's SparseArray cache), so the
             * registration and every later lookup key on the SAME Scene
             * object — the identity the manager's ArrayMap keys on. A bare
             * new Scene(sceneRoot) registered and never matched anything. */
            Scene* fromScene = (fromId < 0) ? nullptr
                    : Scene::getSceneForLayout(sceneRoot, fromId, mContext);
            Scene* toScene = Scene::getSceneForLayout(sceneRoot, toId, mContext);
            if (fromScene == nullptr) {
                tm->setTransition(toScene, transition);
            } else {
                tm->setTransition(fromScene, toScene, transition);
            }
        }
    }
}

} // namespace cdroid
