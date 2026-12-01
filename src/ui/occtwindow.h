#ifndef OCCWINDOW_H
#define OCCWINDOW_H

#include <Aspect_Window.hxx>

class QWidget;

//! Реализация Aspect_Window поверх обычного QWidget.
//! OCCT рисует напрямую в нативное окно виджета (WA_PaintOnScreen),
//! а размеры и видимость берёт у QWidget.
class OcctWindow : public Aspect_Window
{
  DEFINE_STANDARD_RTTIEXT(OcctWindow, Aspect_Window)
public:
  explicit OcctWindow(QWidget* theWidget,
                      const Quantity_NameOfColor theBackColor = Quantity_NOC_MATRAGRAY);

  ~OcctWindow() override { myWidget = nullptr; }

  Aspect_Drawable NativeHandle() const override;
  Aspect_Drawable NativeParentHandle() const override;
  Aspect_TypeOfResize DoResize() override;
  Standard_Boolean IsMapped() const override;
  Standard_Boolean DoMapping() const override { return Standard_True; }
  void Map() const override;
  void Unmap() const override;
  void Position(Standard_Integer& theX1, Standard_Integer& theY1,
                Standard_Integer& theX2, Standard_Integer& theY2) const override;
  Standard_Real Ratio() const override;
  void Size(Standard_Integer& theWidth, Standard_Integer& theHeight) const override;
  Aspect_FBConfig NativeFBConfig() const override { return nullptr; }

private:
  Standard_Integer myXLeft = 0;
  Standard_Integer myYTop = 0;
  Standard_Integer myXRight = 0;
  Standard_Integer myYBottom = 0;
  QWidget* myWidget = nullptr;
};

#endif // OCCWINDOW_H
