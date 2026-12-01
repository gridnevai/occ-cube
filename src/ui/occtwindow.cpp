#include "occtwindow.h"

#include <QWidget>

IMPLEMENT_STANDARD_RTTIEXT(OcctWindow, Aspect_Window)

OcctWindow::OcctWindow(QWidget* theWidget, const Quantity_NameOfColor theBackColor)
    : myWidget(theWidget)
{
  SetBackground(theBackColor);

  // OCCT работает в физических пикселях, QWidget — в логических,
  // поэтому на HiDPI (devicePixelRatio > 1) размеры нужно умножать.
  const QRect aRect = myWidget->rect();
  const double aRatio = myWidget->devicePixelRatioF();
  myXLeft = qRound(aRect.left() * aRatio);
  myYTop = qRound(aRect.top() * aRatio);
  myXRight = qRound(aRect.right() * aRatio);
  myYBottom = qRound(aRect.bottom() * aRatio);
}

Aspect_Drawable OcctWindow::NativeHandle() const
{
  return (Aspect_Drawable)myWidget->winId();
}

Aspect_Drawable OcctWindow::NativeParentHandle() const
{
  QWidget* aParent = myWidget->parentWidget();
  return aParent ? (Aspect_Drawable)aParent->winId() : 0;
}

void OcctWindow::Map() const
{
  myWidget->show();
  myWidget->update();
}

void OcctWindow::Unmap() const
{
  myWidget->hide();
  myWidget->update();
}

Aspect_TypeOfResize OcctWindow::DoResize()
{
  int aMask = 0;
  Aspect_TypeOfResize aMode = Aspect_TOR_UNKNOWN;

  if (!myWidget->isMinimized())
  {
    const QRect aRect = myWidget->rect();
    const double aRatio = myWidget->devicePixelRatioF();
    const int aLeft = qRound(aRect.left() * aRatio);
    const int aTop = qRound(aRect.top() * aRatio);
    const int aRight = qRound(aRect.right() * aRatio);
    const int aBottom = qRound(aRect.bottom() * aRatio);

    if (Abs(aLeft - myXLeft) > 2)
      aMask |= 1;
    if (Abs(aRight - myXRight) > 2)
      aMask |= 2;
    if (Abs(aTop - myYTop) > 2)
      aMask |= 4;
    if (Abs(aBottom - myYBottom) > 2)
      aMask |= 8;

    switch (aMask)
    {
    case 0:  aMode = Aspect_TOR_NO_BORDER; break;
    case 1:  aMode = Aspect_TOR_LEFT_BORDER; break;
    case 2:  aMode = Aspect_TOR_RIGHT_BORDER; break;
    case 4:  aMode = Aspect_TOR_TOP_BORDER; break;
    case 5:  aMode = Aspect_TOR_LEFT_AND_TOP_BORDER; break;
    case 6:  aMode = Aspect_TOR_TOP_AND_RIGHT_BORDER; break;
    case 8:  aMode = Aspect_TOR_BOTTOM_BORDER; break;
    case 9:  aMode = Aspect_TOR_BOTTOM_AND_LEFT_BORDER; break;
    case 10: aMode = Aspect_TOR_RIGHT_AND_BOTTOM_BORDER; break;
    default: break;
    }

    myXLeft = aLeft;
    myYTop = aTop;
    myXRight = aRight;
    myYBottom = aBottom;
  }

  return aMode;
}

Standard_Boolean OcctWindow::IsMapped() const
{
  return !(myWidget->isMinimized() || myWidget->isHidden());
}

void OcctWindow::Position(Standard_Integer& theX1, Standard_Integer& theY1,
                          Standard_Integer& theX2, Standard_Integer& theY2) const
{
  const QRect aRect = myWidget->rect();
  const double aRatio = myWidget->devicePixelRatioF();
  theX1 = qRound(aRect.left() * aRatio);
  theY1 = qRound(aRect.top() * aRatio);
  theX2 = qRound(aRect.right() * aRatio);
  theY2 = qRound(aRect.bottom() * aRatio);
}

Standard_Real OcctWindow::Ratio() const
{
  const QRect aRect = myWidget->rect();
  if (aRect.height() <= 0)
    return 1.0;
  return Standard_Real(aRect.width()) / Standard_Real(aRect.height());
}

void OcctWindow::Size(Standard_Integer& theWidth, Standard_Integer& theHeight) const
{
  const QRect aRect = myWidget->rect();
  const double aRatio = myWidget->devicePixelRatioF();
  theWidth = qRound(aRect.width() * aRatio);
  theHeight = qRound(aRect.height() * aRatio);
}
