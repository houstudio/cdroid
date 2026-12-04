#ifndef __RENDERNODE_H__
#define __RENDERNODE_H__
#include <core/cdroidefs.h>
#include <core/canvas.h>
namespace cdroid{

class CDROID_PUBLIC_API RenderNode{
private:
    float mX,mY,mZ;
    float mScaleX,mScaleY;
    float mElevation;
    float mAlpha;
    float mRotationX,mRotationY,mRotation;
    float mPivotX,mPivotY;
    float mTranslationX,mTranslationY,mTranslationZ;
    float mLeft,mTop,mRight,mBottom;
    bool mClipToOutline;
    Cairo::Matrix mMatrix;
public:
    RenderNode();
    bool  hasIdentityMatrix()const;
    void  getMatrix(Cairo::Matrix&)const;
    void  getInverseMatrix(Cairo::Matrix&)const;
    void  setAlpha(float);
    float getAlpha()const;
    void  setElevation(float);
    float getElevation()const;

    void  setTranslationX(float);
    float getTranslationX()const;
    void  setTranslationY(float);
    float getTranslationY()const;
    void  setTranslationZ(float);
    float getTranslationZ()const;

    void  setRotation(float);
    float getRotation()const;
    void  setRotationX(float);
    float getRotationX()const;
    void  setRotationY(float);
    float getRotationY()const;
    
    void  setScaleX(float);
    float getScaleX()const;
    void  setScaleY(float);
    float getScaleY()const;
 
    void  setPivotX(float);
    float getPivotX()const;
    void  setPivotY(float);
    float getPivotY()const;
    bool resetPivot();
    bool isPivotExplicitlySet()const;

    void  setLeft(float);
    void  setTop(float);
    void  setRight(float);
    void  setBottom(float);
    void  setLeftTopRightBottom(float,float,float,float);

    bool offsetLeftAndRight(int offset);
    bool offsetTopAndBottom(int offset);
    bool getClipToOutline()const;
    void setClipToOutline(bool clip);
};

}
#endif
