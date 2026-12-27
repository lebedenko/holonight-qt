// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonightstyle.h"

#ifndef HOLONIGHT_QT5_PROBE
#include "appearance_runtime.h"
#endif

#include "palette_p.h"
#include "shaperesolver.h"
#include "themeresolver.h"
#ifdef HOLONIGHT_QT5_PROBE
#include "qt5probeappearance.h"
#endif

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDockWidget>
#include <QFrame>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QStatusBar>
#include <QStyleOption>
#include <QStyleOptionComplex>
#include <QStyleOptionHeader>
#include <QTextEdit>
#include <QToolButton>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

namespace {
constexpr qreal kCheckboxRadius = 3.0;  // at the standard 16px indicator size
constexpr qreal kRadiusTight = 2.0;     // tight radius for item-view selection/focus rings
constexpr qreal kRadiusGroove = 3.0;    // progress-bar groove (not a control shape)

constexpr int kComboArrowWidth = 20;
constexpr int kComboInset = 4;
constexpr int kLineEditInset = 4;

std::optional<QRect> editableComboRect(QStyle::ComplexControl control, const QStyleOptionComplex* option,
                                       QStyle::SubControl subControl) {
  if (control != QStyle::CC_ComboBox ||
      (subControl != QStyle::SC_ComboBoxArrow && subControl != QStyle::SC_ComboBoxEditField)) {
    return std::nullopt;
  }
  const auto* combo = qstyleoption_cast<const QStyleOptionComboBox*>(option);
  if (combo == nullptr || !combo->editable) {
    return std::nullopt;
  }
  const QRect bounds = combo->rect;
  const int arrow = std::min(kComboArrowWidth, bounds.width());
  QRect field = bounds;
  if (subControl == QStyle::SC_ComboBoxArrow) {
    field.setLeft(bounds.right() - arrow + 1);
  } else {
    field.adjust(kComboInset, kComboInset, -arrow - kComboInset, -kComboInset);
  }
  return QStyle::visualRect(combo->direction, bounds, field);
}

bool isFramelessComboEditor(const QWidget* widget) {
  const auto* edit = qobject_cast<const QLineEdit*>(widget);
  if (edit == nullptr || edit->hasFrame()) {
    return false;
  }
  const auto* combo = qobject_cast<const QComboBox*>(edit->parentWidget());
  return combo != nullptr && combo->lineEdit() == edit;
}

enum class SurfaceRole : uint8_t {
  Window,
  View,
  SidePanel,
  Container,
};

bool nameContains(const QString& name, const QLatin1String& needle) {
  return name.contains(needle, Qt::CaseInsensitive);
}

bool isNamedSidePanel(const QWidget* widget) {
  if (widget == nullptr) {
    return false;
  }
  const QString className = QString::fromLatin1(widget->metaObject()->className());
  const QString objectName = widget->objectName();
  return nameContains(className, QLatin1String{"PlacesPanel"}) ||
         nameContains(className, QLatin1String{"InformationPanel"}) ||
         nameContains(objectName, QLatin1String{"placesPanel"}) ||
         nameContains(objectName, QLatin1String{"informationPanel"}) ||
         nameContains(objectName, QLatin1String{"placesDock"}) || nameContains(objectName, QLatin1String{"infoDock"});
}

bool isNamedStatusPanel(const QWidget* widget) {
  if (widget == nullptr) {
    return false;
  }
  const QString className = QString::fromLatin1(widget->metaObject()->className());
  const QString objectName = widget->objectName();
  return nameContains(className, QLatin1String{"StatusBar"}) || nameContains(objectName, QLatin1String{"statusBar"}) ||
         nameContains(objectName, QLatin1String{"statusLabel"});
}

SurfaceRole classifyWidgetSurface(const QWidget* widget) {
  if (widget == nullptr) {
    return SurfaceRole::Window;
  }
  if (isNamedSidePanel(widget)) {
    return SurfaceRole::SidePanel;
  }
  if (qobject_cast<const QDockWidget*>(widget) != nullptr) {
    return SurfaceRole::SidePanel;
  }
  if (qobject_cast<const QAbstractItemView*>(widget) != nullptr) {
    return SurfaceRole::View;
  }
  if (qobject_cast<const QStatusBar*>(widget) != nullptr || isNamedStatusPanel(widget)) {
    return SurfaceRole::Container;
  }
  return SurfaceRole::Window;
}

QColor surfaceColor(SurfaceRole role, const Holonight::ColorTokens& tok) {
  switch (role) {
    case SurfaceRole::View:
      return tok.surface;
    case SurfaceRole::SidePanel:
    case SurfaceRole::Container:
      return tok.surfaceElevated;
    case SurfaceRole::Window:
      return tok.background;
  }
  return tok.background;
}

QColor widgetSurfaceColor(const QWidget* widget, const Holonight::ColorTokens& tok) {
  return surfaceColor(classifyWidgetSurface(widget), tok);
}

bool parentUsesSidePanelSurface(const QWidget* widget, const Holonight::ColorTokens& tok) {
  for (const QWidget* parent = widget != nullptr ? widget->parentWidget() : nullptr; parent != nullptr;
       parent = parent->parentWidget()) {
    if (parent->palette().color(QPalette::Window) == tok.surfaceElevated) {
      return true;
    }
  }
  return false;
}

QRect centeredSeparatorRect(const QRect& rect, Qt::Orientation orientation) {
  QRect lineRect = rect;
  if (orientation == Qt::Horizontal) {
    lineRect.setTop(rect.center().y());
    lineRect.setHeight(1);
  } else {
    lineRect.setLeft(rect.center().x());
    lineRect.setWidth(1);
  }
  return lineRect;
}

void drawSeparator(QPainter* painter, const QRect& rect, Qt::Orientation orientation, const QColor& color) {
  painter->fillRect(centeredSeparatorRect(rect, orientation), color);
}

bool shouldSuppressScrollAreaFrame(const QWidget* widget) {
  if (widget == nullptr) {
    return false;
  }
  if (qobject_cast<const QAbstractItemView*>(widget) != nullptr) {
    return true;
  }

  const QString className = QString::fromLatin1(widget->metaObject()->className());
  return widget->inherits("KItemListContainer") || nameContains(className, QLatin1String{"KItemListContainer"});
}

bool usesItemSelection(const QWidget* widget) {
  if (qobject_cast<const QTextEdit*>(widget) != nullptr || qobject_cast<const QPlainTextEdit*>(widget) != nullptr) {
    return false;
  }
  for (const auto* current = widget; current != nullptr; current = current->parentWidget()) {
    if (shouldSuppressScrollAreaFrame(current)) {
      return true;
    }
  }
  return false;
}

bool isTextEditLikeWidget(const QWidget* widget) {
  return qobject_cast<const QTextEdit*>(widget) != nullptr || qobject_cast<const QPlainTextEdit*>(widget) != nullptr;
}

QRectF strokedRectInside(const QRect& rect, qreal penWidth) {
  const qreal inset = penWidth / 2.0;
  return QRectF{rect}.adjusted(inset, inset, -inset, -inset);
}

qreal controlRadius(const QRectF& rect) {
  return Holonight::ShapeResolver::resolve(Holonight::SurfaceRole::Control, Holonight::CornerStyle::Rounded,
                                           rect.size())
      .radius;
}

bool isChamfered(Holonight::CornerMask corners, Holonight::Corner corner) { return corners.testFlag(corner); }

QPainterPath surfacePath(const QRectF& rect, const Holonight::ResolvedShape& shape) {
  QPainterPath path;
  if (rect.isEmpty()) {
    return path;
  }

  const auto cornerExtent = [&shape](Holonight::Corner corner) {
    return isChamfered(shape.chamfered_corners, corner) ? shape.chamfer : shape.radius;
  };
  const qreal top_left = cornerExtent(Holonight::Corner::TopLeft);
  const qreal top_right = cornerExtent(Holonight::Corner::TopRight);
  const qreal bottom_right = cornerExtent(Holonight::Corner::BottomRight);
  const qreal bottom_left = cornerExtent(Holonight::Corner::BottomLeft);

  path.moveTo(rect.left() + top_left, rect.top());
  path.lineTo(rect.right() - top_right, rect.top());
  if (isChamfered(shape.chamfered_corners, Holonight::Corner::TopRight)) {
    path.lineTo(rect.right(), rect.top() + top_right);
  } else {
    path.quadTo(rect.topRight(), QPointF{rect.right(), rect.top() + top_right});
  }
  path.lineTo(rect.right(), rect.bottom() - bottom_right);
  if (isChamfered(shape.chamfered_corners, Holonight::Corner::BottomRight)) {
    path.lineTo(rect.right() - bottom_right, rect.bottom());
  } else {
    path.quadTo(rect.bottomRight(), QPointF{rect.right() - bottom_right, rect.bottom()});
  }
  path.lineTo(rect.left() + bottom_left, rect.bottom());
  if (isChamfered(shape.chamfered_corners, Holonight::Corner::BottomLeft)) {
    path.lineTo(rect.left(), rect.bottom() - bottom_left);
  } else {
    path.quadTo(rect.bottomLeft(), QPointF{rect.left(), rect.bottom() - bottom_left});
  }
  path.lineTo(rect.left(), rect.top() + top_left);
  if (isChamfered(shape.chamfered_corners, Holonight::Corner::TopLeft)) {
    path.lineTo(rect.left() + top_left, rect.top());
  } else {
    path.quadTo(rect.topLeft(), QPointF{rect.left() + top_left, rect.top()});
  }
  path.closeSubpath();
  return path;
}

QPainterPath resolvedSurfacePath(const QRectF& rect, Holonight::SurfaceRole role,
                                 Holonight::CornerStyle style = Holonight::CornerStyle::Inherit) {
  return surfacePath(rect, Holonight::ShapeResolver::resolve(role, style, rect.size()));
}

void drawPlainFrame(QPainter* painter, const QRect& rect, const QColor& color) {
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing, false);
  painter->setPen(QPen{color, 1.0});
  painter->setBrush(Qt::NoBrush);
  painter->drawRect(strokedRectInside(rect, 1.0));
  painter->restore();
}

void drawInputFrame(QPainter* painter, const QRect& rect, const QColor& color, qreal penWidth) {
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setPen(QPen{color, penWidth});
  painter->setBrush(Qt::NoBrush);
  const QRectF frame_rect = strokedRectInside(rect, penWidth);
  painter->drawRoundedRect(frame_rect, controlRadius(frame_rect), controlRadius(frame_rect));
  painter->restore();
}

void drawInputPanel(QPainter* painter, const QRect& rect, const QColor& fill, const QColor& border, qreal penWidth) {
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setPen(Qt::NoPen);
  painter->setBrush(fill);
  const QRectF panel_rect = strokedRectInside(rect, penWidth);
  painter->drawRoundedRect(panel_rect, controlRadius(panel_rect), controlRadius(panel_rect));
  painter->restore();
  drawInputFrame(painter, rect, border, penWidth);
}

void makeSplitterHandleTransparent(QSplitterHandle* handle) {
  if (handle == nullptr) {
    return;
  }
  handle->setAutoFillBackground(false);
  handle->setAttribute(Qt::WA_NoSystemBackground, true);
  handle->setAttribute(Qt::WA_OpaquePaintEvent, false);
}

// Ungrouped role assignments in polish also reset Qt's disabled label colors.
void applyDisabledLabelColors(const QWidget* widget, QPalette& palette, const Holonight::ColorTokens& tok) {
  if (qobject_cast<const QToolButton*>(widget) != nullptr || qobject_cast<const QComboBox*>(widget) != nullptr ||
      isFramelessComboEditor(widget)) {
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, tok.textDisabled);
    palette.setColor(QPalette::Disabled, QPalette::Text, tok.textDisabled);
  }
}

QColor toolButtonFill(const Holonight::ColorTokens& tok, QStyle::State state, bool checked) {
  if (checked) {
    return tok.surfaceRaised;
  }
  return state.testFlag(QStyle::State_Sunken) ? tok.surface : tok.surfaceHover;
}

bool isFlatAutoRaiseToolButton(const QStyleOptionToolButton* option, const QWidget* widget) {
  if ((option->features & QStyleOptionToolButton::MenuButtonPopup) != 0U) {
    return false;
  }

  bool autoRaise = (option->state & QStyle::State_AutoRaise) != 0U;
  if (const auto* toolButton = qobject_cast<const QToolButton*>(widget); toolButton != nullptr) {
    autoRaise = autoRaise || toolButton->autoRaise();
  }
  return autoRaise;
}

bool isAutoRaiseToolButton(const QStyleOption* option, const QWidget* widget) {
  bool autoRaise = (option->state & QStyle::State_AutoRaise) != 0U;
  if (const auto* toolButton = qobject_cast<const QToolButton*>(widget); toolButton != nullptr) {
    autoRaise = autoRaise || toolButton->autoRaise();
  }
  return autoRaise;
}

bool isFlatButtonOption(const QStyleOption* option) {
  const auto* buttonOpt = qstyleoption_cast<const QStyleOptionButton*>(option);
  return buttonOpt != nullptr && (buttonOpt->features & QStyleOptionButton::Flat) != 0U;
}

bool drawFlatButtonPanelIfNeeded(const QStyleOption* option, QPainter* painter, const Holonight::ColorTokens& tok) {
  if (!isFlatButtonOption(option)) {
    return false;
  }

  const bool hovered = (option->state & QStyle::State_MouseOver) != 0U;
  const bool pressed = (option->state & QStyle::State_Sunken) != 0U;
  const bool checked = (option->state & QStyle::State_On) != 0U;
  if (!hovered && !pressed && !checked) {
    return true;
  }

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setPen(Qt::NoPen);
  painter->setBrush((pressed || checked) ? tok.surface : tok.surfaceHover);
  const QRectF panel_rect = option->rect.adjusted(1, 1, -1, -1);
  painter->drawRoundedRect(panel_rect, controlRadius(panel_rect), controlRadius(panel_rect));
  painter->restore();
  return true;
}
}  // namespace

#ifdef HOLONIGHT_QT5_PROBE
HoloniightStyle::HoloniightStyle()
    : QProxyStyle(QStringLiteral("fusion")),
      config_{Holonight::qt5ProbeAppearance()},
      tokens_{Holonight::ThemeResolver::resolve(config_)},
      palette_{Holonight::buildPalette(tokens_)} {}
#else
HoloniightStyle::HoloniightStyle()
    : QProxyStyle(QStringLiteral("fusion")),
      appearance_reader_{Holonight::sharedAppearanceReader()},
      config_{appearance_reader_->appearance()},
      tokens_{Holonight::ThemeResolver::resolve(config_)},
      palette_{Holonight::buildPalette(tokens_)} {
  connect(appearance_reader_, &Holonight::AppearanceReader::appearanceChanged, this, &HoloniightStyle::reloadTheme);
}
#endif

QPalette HoloniightStyle::standardPalette() const { return palette_; }

void HoloniightStyle::polish(QPalette& palette) {
  palette = standardPalette();
  QProxyStyle::polish(palette);
}

void HoloniightStyle::polish(QWidget* widget) {
  QProxyStyle::polish(widget);
  if (widget == nullptr) {
    return;
  }

  // Menu bars inherit the window palette. Writing every role here would replace
  // explicit item colors and pin them across appearance changes.
  if (qobject_cast<QMenuBar*>(widget) != nullptr) {
    return;
  }
  if (qobject_cast<QMenu*>(widget) != nullptr) {
    widget->setAttribute(Qt::WA_TranslucentBackground);
  }

  const auto& tok = tokens();
  QPalette palette = widget->palette();
  SurfaceRole surfaceRole = classifyWidgetSurface(widget);
  QColor windowSurface = widgetSurfaceColor(widget, tok);
  if (surfaceRole == SurfaceRole::Window &&
      (palette.color(QPalette::Window) == tok.surfaceElevated || parentUsesSidePanelSurface(widget, tok))) {
    surfaceRole = SurfaceRole::SidePanel;
    windowSurface = surfaceColor(surfaceRole, tok);
  }
  palette.setColor(QPalette::Window, windowSurface);
  palette.setColor(QPalette::WindowText, tok.textPrimary);
  palette.setColor(QPalette::Base, surfaceRole == SurfaceRole::SidePanel ? tok.surface : windowSurface);
  palette.setColor(QPalette::AlternateBase, palette.color(QPalette::Base));
  palette.setColor(QPalette::Text, tok.textPrimary);
  palette.setColor(QPalette::Button, tok.surfaceRaised);
  palette.setColor(QPalette::ButtonText, tok.textPrimary);
  applyDisabledLabelColors(widget, palette, tok);
  palette.setColor(QPalette::Highlight, tok.primary);
  palette.setColor(QPalette::HighlightedText, tok.onPrimary);
  if (usesItemSelection(widget)) {
    palette.setColor(QPalette::Highlight, tok.surfaceSelected);
    palette.setColor(QPalette::HighlightedText, tok.textPrimary);
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, tok.textDisabled);
  }
  palette.setColor(QPalette::Mid, tok.borderPassive);
  palette.setColor(QPalette::Shadow, tok.borderPassive);

  if (auto* splitter = qobject_cast<QSplitter*>(widget); splitter != nullptr) {
    widget->setPalette(palette);
    splitter->setHandleWidth(pixelMetric(PM_SplitterWidth, nullptr, splitter));
    for (int i = 1; i < splitter->count(); ++i) {
      makeSplitterHandleTransparent(splitter->handle(i));
    }
  } else if (auto* handle = qobject_cast<QSplitterHandle*>(widget); handle != nullptr) {
    widget->setPalette(palette);
    makeSplitterHandleTransparent(handle);
  } else if (auto* view = qobject_cast<QAbstractItemView*>(widget); view != nullptr) {
    view->viewport()->setAttribute(Qt::WA_Hover);
    palette.setColor(QPalette::Base, surfaceRole == SurfaceRole::SidePanel ? windowSurface : tok.surface);
    palette.setColor(QPalette::AlternateBase, palette.color(QPalette::Base));
    view->setPalette(palette);
    view->viewport()->setPalette(palette);
    view->viewport()->setAutoFillBackground(true);
    view->viewport()->setBackgroundRole(QPalette::Base);
  } else if (auto* graphics = qobject_cast<QGraphicsView*>(widget); graphics != nullptr && usesItemSelection(widget)) {
    graphics->setPalette(palette);
    graphics->viewport()->setPalette(palette);
    if (graphics->scene() != nullptr) {
      // Graphics items inherit the scene palette, independently of their view.
      graphics->scene()->setPalette(palette);
    }
  } else if (auto* textEdit = qobject_cast<QTextEdit*>(widget); textEdit != nullptr) {
    palette.setColor(QPalette::Base, tok.surface);
    palette.setColor(QPalette::AlternateBase, tok.surface);
    textEdit->setPalette(palette);
    textEdit->viewport()->setPalette(palette);
    textEdit->viewport()->setAutoFillBackground(true);
    textEdit->viewport()->setBackgroundRole(QPalette::Base);
  } else if (auto* plainTextEdit = qobject_cast<QPlainTextEdit*>(widget); plainTextEdit != nullptr) {
    palette.setColor(QPalette::Base, tok.surface);
    palette.setColor(QPalette::AlternateBase, tok.surface);
    plainTextEdit->setPalette(palette);
    plainTextEdit->viewport()->setPalette(palette);
    plainTextEdit->viewport()->setAutoFillBackground(true);
    plainTextEdit->viewport()->setBackgroundRole(QPalette::Base);
  } else if (surfaceRole == SurfaceRole::Container) {
    widget->setPalette(palette);
    widget->setAutoFillBackground(true);
    widget->setBackgroundRole(QPalette::Window);
  } else {
    widget->setPalette(palette);
    if (surfaceRole == SurfaceRole::SidePanel) {
      widget->setAutoFillBackground(true);
      widget->setBackgroundRole(QPalette::Window);
    }
  }
}

int HoloniightStyle::pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const {
  switch (metric) {
    case PM_DefaultFrameWidth:
      return 1;
    case PM_MenuPanelWidth:
      return 1;
    case PM_SplitterWidth:
      return 1;
    case PM_DockWidgetSeparatorExtent:
      return 1;
    case PM_ButtonMargin:
      return scaledMetric(6);
    case PM_ButtonDefaultIndicator:
      return 0;
    case PM_MenuBarHMargin:
      return scaledMetric(4);
    case PM_MenuBarVMargin:
      return scaledMetric(2);
    case PM_MenuBarItemSpacing:
      return scaledMetric(6);
    case PM_MenuBarPanelWidth:
      return 0;
    case PM_ToolBarIconSize:
      return scaledMetric(16);
    case PM_SmallIconSize:
      return scaledMetric(16);
    case PM_LargeIconSize:
      return scaledMetric(32);
    case PM_ScrollBarExtent:
      return scaledMetric(8);
    case PM_ScrollBarSliderMin:
      return scaledMetric(20);
    case PM_SliderThickness:
      return scaledMetric(14);
    case PM_SliderLength:
      return scaledMetric(14);
    case PM_TabBarTabHSpace:
      return scaledMetric(16);
    case PM_TabBarTabVSpace:
      return scaledMetric(6);
    case PM_IndicatorWidth:
      return scaledMetric(16);
    case PM_IndicatorHeight:
      return scaledMetric(16);
    case PM_ExclusiveIndicatorWidth:
      return scaledMetric(16);
    case PM_ExclusiveIndicatorHeight:
      return scaledMetric(16);
    default:
      return QProxyStyle::pixelMetric(metric, option, widget);
  }
}

int HoloniightStyle::scaledMetric(int value) const {
  return (std::max)(1, static_cast<int>(std::lround(static_cast<qreal>(value) * config_.layout_scale)));
}

bool HoloniightStyle::drawShapedFrameImpl(const QStyleOption* option, QPainter* painter) const {
  const auto* frameOpt = qstyleoption_cast<const QStyleOptionFrame*>(option);
  if (frameOpt != nullptr) {
    const int frameShape = frameOpt->frameShape;
    if (frameShape == QFrame::HLine || frameShape == QFrame::VLine) {
      const auto& tok = tokens();
      painter->save();
      const Qt::Orientation orientation = frameShape == QFrame::HLine ? Qt::Horizontal : Qt::Vertical;
      drawSeparator(painter, option->rect, orientation, tok.borderPassive);
      painter->restore();
      return true;
    }
  }
  return false;
}

bool HoloniightStyle::drawMenuItemImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto* opt = qstyleoption_cast<const QStyleOptionMenuItem*>(option);
  if (opt == nullptr) {
    return false;
  }
  if (opt->menuItemType == QStyleOptionMenuItem::Separator) {
    painter->save();
    const int mid = option->rect.center().y();
    painter->setPen(option->palette.color(QPalette::Mid));
    painter->drawLine(option->rect.left() + 8, mid, option->rect.right() - 8, mid);
    painter->restore();
    return true;
  }
  if ((opt->state & (State_Selected | State_MouseOver)) != 0U) {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const QRectF panel_rect = option->rect.adjusted(2, 1, -2, -1);
    const auto radius = controlRadius(panel_rect);
    if (opt->state.testFlag(State_Selected) && qobject_cast<const QMenu*>(widget) != nullptr) {
      // Fusion paints the selected menu item edge to edge. Keep its highlight inside our rounded inset.
      QPainterPath clip;
      clip.addRoundedRect(panel_rect, radius, radius);
      painter->setClipPath(clip, Qt::IntersectClip);
      QProxyStyle::drawControl(CE_MenuItem, option, painter, widget);
      painter->restore();
      return true;
    }
    painter->setPen(Qt::NoPen);
    painter->setBrush(option->palette.color(QPalette::Highlight));
    painter->drawRoundedRect(panel_rect, radius, radius);
    painter->restore();
  }
  QProxyStyle::drawControl(CE_MenuItem, option, painter, widget);
  return true;
}

void HoloniightStyle::drawPanelToolButtonImpl(const QStyleOption* option, QPainter* painter,
                                              const QWidget* widget) const {
  const auto& tok = tokens();

  const auto* toolOpt = qstyleoption_cast<const QStyleOptionToolButton*>(option);
  const bool flatAutoRaise =
      toolOpt != nullptr ? isFlatAutoRaiseToolButton(toolOpt, widget) : isAutoRaiseToolButton(option, widget);
  const bool hovered = (option->state & State_MouseOver) != 0U;
  const bool pressed = (option->state & State_Sunken) != 0U;
  const bool checked = (option->state & State_On) != 0U;

  if (flatAutoRaise) {
    if (!hovered && !pressed && !checked) {
      return;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(toolButtonFill(tok, option->state, checked));
    const QRectF panel_rect = option->rect.adjusted(1, 1, -1, -1);
    painter->drawRoundedRect(panel_rect, controlRadius(panel_rect), controlRadius(panel_rect));
    painter->restore();
    return;
  }

  drawPanelButtonImpl(option, painter);
}

void HoloniightStyle::drawFrameImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto& tok = tokens();

  if (shouldSuppressScrollAreaFrame(widget)) {
    return;
  }
  if (isTextEditLikeWidget(widget)) {
    const bool focused = (option->state & State_HasFocus) != 0U;
    const qreal borderWidth = 1.0;
    drawInputPanel(painter, option->rect, option->palette.color(QPalette::Base),
                   focused ? tok.borderFocus : tok.borderPassive, borderWidth);
    return;
  }
  drawPlainFrame(painter, option->rect, tok.borderPassive);
}

bool HoloniightStyle::drawToolBarImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  // Fusion adds a bright top rule. Suppress only the edge shared with our menu bar.
  const auto* window = widget != nullptr ? qobject_cast<const QMainWindow*>(widget->parentWidget()) : nullptr;
  const auto* bar = window != nullptr ? qobject_cast<const QMenuBar*>(window->menuWidget()) : nullptr;
  if (bar == nullptr || bar->style() != proxy() || !bar->isVisible() || widget->isWindow() ||
      !option->state.testFlag(State_Horizontal) || widget->y() != bar->geometry().bottom() + 1) {
    return false;
  }
  painter->save();
  painter->setClipRect(option->rect.adjusted(0, 1, 0, 0), Qt::IntersectClip);
  QProxyStyle::drawControl(CE_ToolBar, option, painter, widget);
  painter->restore();
  return true;
}

bool HoloniightStyle::drawMenuBarItemImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto* item = qstyleoption_cast<const QStyleOptionMenuItem*>(option);
  if (item == nullptr) {
    return false;
  }
  const bool enabled = item->state.testFlag(State_Enabled);
  const bool highlighted = enabled && (item->state & (State_Selected | State_Sunken)) != 0U;
  QPalette palette = item->palette;
  if (!enabled) {
    palette.setCurrentColorGroup(QPalette::Disabled);
    if (!palette.isBrushSet(QPalette::Disabled, QPalette::ButtonText)) {
      palette.setColor(QPalette::Disabled, QPalette::ButtonText, tokens().textDisabled);
    }
  }
  if (highlighted) {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(palette.brush(QPalette::Highlight));
    const QRectF panel = item->rect.adjusted(1, 1, -1, -1);
    const auto radius = controlRadius(panel);
    painter->drawRoundedRect(panel, radius, radius);
    // Alt navigation sets HasFocus on every item, but only the current one is
    // selected. A sunken item has handed keyboard navigation to its popup.
    if (item->state.testFlag(State_HasFocus) && !item->state.testFlag(State_Sunken)) {
      painter->setBrush(Qt::NoBrush);
      painter->setPen(QPen{tokens().borderFocus, 2});
      painter->drawRoundedRect(panel, radius, radius);
    }
    painter->restore();
  }
  // Fusion paints a square panel and an item-local baseline even for idle items.
  if (!item->icon.isNull()) {
    const int size = pixelMetric(PM_SmallIconSize, item, widget);
    const auto rect = alignedRect(item->direction, Qt::AlignCenter, QSize{size, size}, item->rect);
    item->icon.paint(painter, rect, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
  } else {
    int flags = Qt::AlignCenter | Qt::TextSingleLine | Qt::TextShowMnemonic;
    if (proxy()->styleHint(SH_UnderlineShortcut, item, widget) == 0) {
      flags |= Qt::TextHideMnemonic;
    }
    drawItemText(painter, item->rect, flags, palette, enabled, item->text,
                 highlighted ? QPalette::HighlightedText : QPalette::ButtonText);
  }
  return true;
}

void HoloniightStyle::drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                                  const QWidget* widget) const {
  switch (element) {
    case CE_ShapedFrame:
      if (drawShapedFrameImpl(option, painter)) {
        return;
      }
      break;
    case CE_PushButton:
      drawControl(CE_PushButtonBevel, option, painter, widget);
      drawControl(CE_PushButtonLabel, option, painter, widget);
      return;
    case CE_PushButtonLabel: {
      const auto* btnOpt = qstyleoption_cast<const QStyleOptionButton*>(option);
      if (btnOpt != nullptr && (btnOpt->features & QStyleOptionButton::DefaultButton) != 0U) {
        const auto& tok = tokens();
        QStyleOptionButton labelOpt = *btnOpt;
        const auto group = labelOpt.palette.currentColorGroup();
        const auto foreground = labelOpt.palette.isBrushSet(group, QPalette::HighlightedText)
                                    ? labelOpt.palette.color(group, QPalette::HighlightedText)
                                    : tok.onPrimary;
        labelOpt.palette.setColor(group, QPalette::ButtonText, foreground);
        QProxyStyle::drawControl(element, &labelOpt, painter, widget);
        return;
      }
      break;
    }
    case CE_PushButtonBevel:
      drawPushButtonBevelImpl(option, painter);
      return;
    case CE_CheckBox:
      drawCheckBoxImpl(option, painter, widget);
      return;
    case CE_RadioButton:
      drawRadioButtonImpl(option, painter, widget);
      return;
    case CE_MenuItem:
      if (drawMenuItemImpl(option, painter, widget)) {
        return;
      }
      break;
    case CE_ToolBar:
      if (drawToolBarImpl(option, painter, widget)) {
        return;
      }
      break;
    case CE_MenuBarEmptyArea: {
      // QMenuBar clips this pass to the gaps and margins, including the full bottom edge.
      QRect edge = option->rect;
      edge.setTop(edge.bottom());
      painter->fillRect(edge, option->palette.brush(QPalette::Mid));
      return;
    }
    case CE_MenuBarItem:
      if (drawMenuBarItemImpl(option, painter, widget)) {
        return;
      }
      break;
    case CE_ProgressBar:
      drawControl(CE_ProgressBarGroove, option, painter, widget);
      drawControl(CE_ProgressBarContents, option, painter, widget);
      drawControl(CE_ProgressBarLabel, option, painter, widget);
      return;
    case CE_ProgressBarGroove: {
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing);
      painter->setPen(Qt::NoPen);
      painter->setBrush(option->palette.color(QPalette::Base));
      painter->drawRoundedRect(option->rect, kRadiusGroove, kRadiusGroove);
      painter->restore();
      return;
    }
    case CE_ProgressBarContents: {
      const auto* opt = qstyleoption_cast<const QStyleOptionProgressBar*>(option);
      if (opt == nullptr || opt->maximum == opt->minimum) {
        break;
      }
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing);
      painter->setPen(Qt::NoPen);
      painter->setBrush(option->palette.color(QPalette::Highlight));
      const double ratio =
          static_cast<double>(opt->progress - opt->minimum) / static_cast<double>(opt->maximum - opt->minimum);
      QRect fill = option->rect;
      fill.setWidth(static_cast<int>(fill.width() * ratio));
      painter->drawRoundedRect(fill, kRadiusGroove, kRadiusGroove);
      painter->restore();
      return;
    }
    case CE_TabBarTab:
      drawTabBarTabImpl(option, painter, widget);
      return;
    case CE_ScrollBarSlider: {
      const auto& tok = tokens();
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing);
      painter->setPen(Qt::NoPen);
      const bool hovered = (option->state & State_MouseOver) != 0U;
      painter->setBrush(hovered ? tok.primary : tok.borderPassive);
      const QRectF indicator_rect = option->rect.adjusted(1, 1, -1, -1);
      painter->drawRoundedRect(indicator_rect, controlRadius(indicator_rect), controlRadius(indicator_rect));
      painter->restore();
      return;
    }
    case CE_ScrollBarAddLine:
    case CE_ScrollBarSubLine:
      return;
    case CE_ScrollBarAddPage:
    case CE_ScrollBarSubPage: {
      const auto& tok = tokens();
      painter->save();
      painter->setPen(Qt::NoPen);
      painter->setBrush(tok.surface);
      painter->drawRect(option->rect);
      painter->restore();
      return;
    }
    case CE_Header:
      drawHeaderImpl(option, painter, widget);
      return;
    case CE_Splitter: {
      const auto& tok = tokens();
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing, false);
      if ((option->state & State_Horizontal) != 0U) {
        drawSeparator(painter, option->rect, Qt::Vertical, tok.borderPassive);
      } else {
        drawSeparator(painter, option->rect, Qt::Horizontal, tok.borderPassive);
      }
      painter->restore();
      return;
    }
    case CE_ItemViewItem: {
      drawItemViewItemImpl(option, painter, widget);
      return;
    }
    default:
      break;
  }

  QProxyStyle::drawControl(element, option, painter, widget);
}

void HoloniightStyle::drawPushButtonBevelImpl(const QStyleOption* option, QPainter* painter) const {
  drawPanelButtonImpl(option, painter);
}

namespace {
bool hasKeyboardFocus(const QStyleOption& option) {
  return option.state.testFlag(QStyle::State_Enabled) && option.state.testFlag(QStyle::State_HasFocus) &&
         option.state.testFlag(QStyle::State_KeyboardFocusChange);
}

// The indicator can touch the widget edge. Keep both strokes inside it.
void paintIndicatorFocus(QPainter* painter, const QRect& indicator, qreal radius, const QColor& focus,
                         const QColor& edge) {
  painter->setBrush(Qt::NoBrush);
  painter->setPen(QPen{edge, 1.0});
  painter->drawRoundedRect(QRectF(indicator).adjusted(2.5, 2.5, -2.5, -2.5), radius - 2.5, radius - 2.5);
  painter->setPen(QPen{focus, 2.0});
  painter->drawRoundedRect(QRectF(indicator).adjusted(1, 1, -1, -1), radius - 1, radius - 1);
}

void paintCheckboxIndicator(const QStyleOption& option, QPainter* painter, const QColor& focus = {}) {
  QPalette::ColorGroup group = QPalette::Inactive;
  if (!option.state.testFlag(QStyle::State_Enabled)) {
    group = QPalette::Disabled;
  } else if (option.state.testFlag(QStyle::State_Active)) {
    group = QPalette::Active;
  }
  const auto& palette = option.palette;
  const bool marked = (option.state & (QStyle::State_On | QStyle::State_NoChange)) != 0U;
  const QRectF rect = QRectF(option.rect).adjusted(0.5, 0.5, -0.5, -0.5);
  const qreal scale = std::min(option.rect.width(), option.rect.height()) / 16.0;
  const qreal radius = kCheckboxRadius * scale;
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setPen(QPen{palette.color(group, marked ? QPalette::Highlight : QPalette::Mid), 1.0});
  painter->setBrush(palette.color(group, marked ? QPalette::Highlight : QPalette::Base));
  painter->drawRoundedRect(rect, radius, radius);
  if (marked) {
    painter->setPen(
        QPen{palette.color(group, QPalette::HighlightedText), 2.0 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin});
    const auto point = [&](qreal xCoordinate, qreal yCoordinate) {
      return QPointF{option.rect.left() + (xCoordinate * option.rect.width() / 16.0),
                     option.rect.top() + (yCoordinate * option.rect.height() / 16.0)};
    };
    if (option.state.testFlag(QStyle::State_NoChange)) {
      painter->drawLine(point(4, 8), point(12, 8));
    } else {
      QPainterPath check;
      check.moveTo(point(4, 8));
      check.lineTo(point(7, 11));
      check.lineTo(point(12, 5));
      painter->setBrush(Qt::NoBrush);
      painter->drawPath(check);
    }
  }
  if (focus.isValid() && hasKeyboardFocus(option)) {
    paintIndicatorFocus(painter, option.rect, radius, focus, palette.color(group, QPalette::Window));
  } else if (!focus.isValid() && option.state.testFlag(QStyle::State_HasFocus) &&
             option.state.testFlag(QStyle::State_KeyboardFocusChange)) {
    painter->setPen(QPen{palette.color(group, QPalette::Highlight), 1.0});
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(rect.adjusted(-2, -2, 2, 2), radius + 2, radius + 2);
  }
  painter->restore();
}
}  // namespace

void HoloniightStyle::drawCheckBoxImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto* opt = qstyleoption_cast<const QStyleOptionButton*>(option);
  if (opt == nullptr) {
    return;
  }
  QStyleOption indicator = *option;
  indicator.rect = subElementRect(SE_CheckBoxIndicator, option, widget);
  paintCheckboxIndicator(indicator, painter, tokens().borderFocus);
  QStyleOptionButton label = *opt;
  label.rect = subElementRect(SE_CheckBoxContents, option, widget);
  drawControl(CE_CheckBoxLabel, &label, painter, widget);
}

void HoloniightStyle::drawRadioButtonImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto* opt = qstyleoption_cast<const QStyleOptionButton*>(option);
  if (opt == nullptr) {
    return;
  }
  const auto& pal = option->palette;
  const bool checked = (opt->state & State_On) != 0U;
  const QRect indicator = subElementRect(SE_RadioButtonIndicator, option, widget);
  const QRectF borderRect = QRectF(indicator).adjusted(0.5, 0.5, -0.5, -0.5);

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setPen(QPen{pal.color(QPalette::Mid), 1.0});
  painter->setBrush(checked ? pal.color(QPalette::Highlight) : pal.color(QPalette::Base));
  painter->drawEllipse(borderRect);
  if (checked) {
    painter->setPen(Qt::NoPen);
    painter->setBrush(pal.color(QPalette::HighlightedText));
    painter->drawEllipse(QRectF(indicator).adjusted(4.5, 4.5, -4.5, -4.5));
  }
  if (hasKeyboardFocus(*opt)) {
    paintIndicatorFocus(painter, indicator, indicator.width() / 2.0, tokens().borderFocus, pal.color(QPalette::Window));
  }
  painter->restore();

  QStyleOptionButton labelOpt = *opt;
  labelOpt.rect = subElementRect(SE_RadioButtonContents, option, widget);
  drawControl(CE_RadioButtonLabel, &labelOpt, painter, widget);
}

void HoloniightStyle::drawTabBarTabImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto* opt = qstyleoption_cast<const QStyleOptionTab*>(option);
  if (opt == nullptr) {
    return;
  }
  const auto& tok = tokens();
  const bool selected = (opt->state & State_Selected) != 0U;
  const bool hovered = ((opt->state & State_MouseOver) != 0U) && !selected;

  painter->save();
  painter->setPen(Qt::NoPen);
  QColor bgColor = tok.surface;
  if (selected) {
    bgColor = tok.surface;
  } else if (hovered) {
    bgColor = tok.surfaceHover;
  }
  painter->setBrush(bgColor);
  painter->drawRect(option->rect);
  if (selected) {
    painter->setPen(QPen{tok.borderActive, 2});
    const QRect tabRect = option->rect;
    painter->drawLine(tabRect.left() + 2, tabRect.bottom(), tabRect.right() - 2, tabRect.bottom());
  }
  painter->restore();
  drawControl(CE_TabBarTabLabel, option, painter, widget);
}

void HoloniightStyle::drawHeaderImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto* opt = qstyleoption_cast<const QStyleOptionHeader*>(option);
  if (opt == nullptr) {
    return;
  }
  const auto& tok = tokens();
  painter->save();
  const bool hovered = (opt->state & State_MouseOver) != 0U;
  painter->setPen(Qt::NoPen);
  painter->setBrush(hovered ? tok.surfaceHover : tok.surface);
  painter->drawRect(opt->rect);
  painter->setPen(QPen{tok.borderPassive, 1});
  painter->drawLine(opt->rect.bottomLeft(), opt->rect.bottomRight());
  painter->drawLine(opt->rect.topRight(), opt->rect.bottomRight());
  if (opt->sortIndicator != QStyleOptionHeader::None) {
    const QRect arrowRect = subElementRect(SE_HeaderArrow, opt, widget);
    paintArrow(painter, arrowRect,
               opt->sortIndicator == QStyleOptionHeader::SortDown ? ArrowDirection::Down : ArrowDirection::Up,
               tok.textPrimary);
  }
  const QRect labelRect = subElementRect(SE_HeaderLabel, opt, widget);
  painter->setPen(tok.textMuted);
  painter->drawText(labelRect, Qt::AlignVCenter | Qt::AlignLeft, opt->text);
  painter->restore();
}

// ── Helpers ──────────────────────────────────────────────────────────────────

const Holonight::ColorTokens& HoloniightStyle::tokens() const { return tokens_; }

void HoloniightStyle::reloadTheme() {
#ifdef HOLONIGHT_QT5_PROBE
  const Holonight::ResolvedAppearance newConfig = Holonight::qt5ProbeAppearance();
#else
  const Holonight::ResolvedAppearance newConfig = appearance_reader_->appearance();
#endif
  const Holonight::ColorTokens newTokens = Holonight::ThemeResolver::resolve(newConfig);
  if (newTokens == tokens_ && newConfig.color_mode == config_.color_mode &&
      newConfig.layout_scale == config_.layout_scale && newConfig.icon_theme == config_.icon_theme &&
      newConfig.fallback_icon_theme == config_.fallback_icon_theme) {
    return;
  }

  const bool icons_changed = Holonight::buildPalette(newTokens) != palette_ ||
                             newConfig.icon_theme != config_.icon_theme ||
                             newConfig.fallback_icon_theme != config_.fallback_icon_theme;
  config_ = newConfig;
  tokens_ = newTokens;
  palette_ = Holonight::buildPalette(tokens_);

  if (qApp == nullptr) {
    return;
  }

  const QPalette current = qApp->palette();
  QPalette resolved = current.resolve(palette_);
#ifdef HOLONIGHT_QT5_PROBE
  resolved.resolve(current.resolve());
#else
  resolved.setResolveMask(current.resolveMask());
#endif
  if (icons_changed) {
    QPixmapCache::clear();
  }
  if (resolved != current) {
    qApp->setPalette(resolved);
  }
  const QWidgetList widgets = qApp->allWidgets();
  for (QWidget* widget : widgets) {
    if (widget == nullptr) {
      continue;
    }
    unpolish(widget);
    polish(widget);
    widget->update();
  }
}

void HoloniightStyle::paintArrow(QPainter* painter, const QRect& rect, ArrowDirection direction, const QColor& color) {
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  const QPen pen{color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin};
  painter->setPen(pen);
  painter->setBrush(Qt::NoBrush);
  const qreal arrowX = rect.center().x();
  const qreal arrowY = rect.center().y();
  QPolygonF chevron;
  switch (direction) {
    case ArrowDirection::Down:
      chevron << QPointF{arrowX - 4, arrowY - 2} << QPointF{arrowX, arrowY + 2} << QPointF{arrowX + 4, arrowY - 2};
      break;
    case ArrowDirection::Up:
      chevron << QPointF{arrowX - 4, arrowY + 2} << QPointF{arrowX, arrowY - 2} << QPointF{arrowX + 4, arrowY + 2};
      break;
    case ArrowDirection::Left:
      chevron << QPointF{arrowX + 2, arrowY - 4} << QPointF{arrowX - 2, arrowY} << QPointF{arrowX + 2, arrowY + 4};
      break;
    case ArrowDirection::Right:
      chevron << QPointF{arrowX - 2, arrowY - 4} << QPointF{arrowX + 2, arrowY} << QPointF{arrowX - 2, arrowY + 4};
      break;
  }
  painter->drawPolyline(chevron);
  painter->restore();
}

// ── drawPrimitive helpers ─────────────────────────────────────────────────────

void HoloniightStyle::drawPanelButtonImpl(const QStyleOption* option, QPainter* painter) const {
  if (drawFlatButtonPanelIfNeeded(option, painter, tokens())) {
    return;
  }

  const auto& tok = tokens();
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  const bool hovered = (option->state & State_MouseOver) != 0U;
  const bool pressed = (option->state & State_Sunken) != 0U;
  const bool focused = (option->state & State_HasFocus) != 0U;
  const auto* btnOpt = qstyleoption_cast<const QStyleOptionButton*>(option);
  const bool isDefault = btnOpt != nullptr && (btnOpt->features & QStyleOptionButton::DefaultButton) != 0U;

  const auto role = isDefault ? QPalette::Highlight : QPalette::Button;
  const auto textRole = isDefault ? QPalette::HighlightedText : QPalette::ButtonText;
  const auto group = option->palette.currentColorGroup();
  const auto effective = [&](QPalette::ColorRole key, const QColor& fallback) {
    return option->palette.isBrushSet(group, key) ? option->palette.color(group, key) : fallback;
  };
  QColor fill = effective(role, isDefault ? tok.primary : tok.surfaceRaised);
  if (option->state.testFlag(State_Enabled) && (pressed || hovered)) {
    const auto text = effective(textRole, isDefault ? tok.onPrimary : tok.textPrimary);
    fill = Holonight::detail::interactionFill(fill, text, pressed);
  }
  const int borderWidth = 1;
  painter->setPen(QPen{focused ? tok.borderFocus : tok.borderPassive, static_cast<qreal>(borderWidth)});
  painter->setBrush(fill);
  const QRectF panel_rect = option->rect.adjusted(borderWidth, borderWidth, -borderWidth, -borderWidth);
  painter->drawRoundedRect(panel_rect, controlRadius(panel_rect), controlRadius(panel_rect));
  painter->restore();
}

void HoloniightStyle::drawPanelItemViewImpl(const QStyleOption* option, QPainter* painter) const {
  const auto* opt = option;
  const auto& tok = tokens();
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setPen(Qt::NoPen);
  const bool selected = (opt->state & State_Selected) != 0U;
  const bool enabled = opt->state.testFlag(State_Enabled);
  const bool hovered = enabled && opt->state.testFlag(State_MouseOver);
  const bool focused = enabled && opt->state.testFlag(State_HasFocus);
  if (selected) {
    painter->setBrush(hovered ? tok.surfaceSelectedHover : tok.surfaceSelected);
    // Keep a single outline inside the item even when focus and selection share a color.
    const qreal width = focused && tok.borderFocus == tok.selectionIndicator ? 2.0 : 1.0;
    painter->setPen(QPen{focused ? tok.borderFocus : tok.selectionIndicator, width});
    painter->drawRoundedRect(strokedRectInside(option->rect.adjusted(1, 1, -1, -1), width), kRadiusTight, kRadiusTight);
  } else if (hovered) {
    painter->setBrush(tok.surfaceHover);
    painter->drawRoundedRect(strokedRectInside(option->rect.adjusted(1, 1, -1, -1), 1), kRadiusTight, kRadiusTight);
  }
  if (focused && !selected) {
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen{tok.borderFocus, 1});
    painter->drawRoundedRect(strokedRectInside(option->rect.adjusted(1, 1, -1, -1), 1), kRadiusTight, kRadiusTight);
  }
  painter->restore();
}

void HoloniightStyle::drawItemViewItemImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto* opt = qstyleoption_cast<const QStyleOptionViewItem*>(option);
  if (opt == nullptr) {
    return;
  }

  const auto& tok = tokens();
  const bool selected = (opt->state & State_Selected) != 0U;
  const bool enabled = (opt->state & State_Enabled) != 0U;

  painter->save();
  if (!selected && (opt->features & QStyleOptionViewItem::Alternate) != 0U) {
    painter->fillRect(opt->rect, tok.surfaceElevated);
  }
  drawPanelItemViewImpl(option, painter);

  if (opt->features.testFlag(QStyleOptionViewItem::HasCheckIndicator)) {
    // Copy only the common option fields used by the shared indicator painter.
    QStyleOption check;
    check.QStyleOption::operator=(*opt);
    check.rect = subElementRect(SE_ItemViewItemCheckIndicator, opt, widget);
    check.state &= ~(State_On | State_Off | State_NoChange | State_HasFocus);
    if (opt->checkState == Qt::Checked) {
      check.state |= State_On;
    } else if (opt->checkState == Qt::PartiallyChecked) {
      check.state |= State_NoChange;
    } else {
      check.state |= State_Off;
    }
    paintCheckboxIndicator(check, painter);
  }
  const QRect textRect = subElementRect(SE_ItemViewItemText, opt, widget);
  if (!opt->icon.isNull() && opt->features.testFlag(QStyleOptionViewItem::HasDecoration)) {
    const QRect iconRect = subElementRect(SE_ItemViewItemDecoration, opt, widget);
    opt->icon.paint(painter, iconRect, opt->decorationAlignment, enabled ? QIcon::Normal : QIcon::Disabled,
                    selected ? QIcon::On : QIcon::Off);
  }

  QColor textColor = enabled ? tok.textPrimary : tok.textDisabled;
  if (!enabled) {
    textColor = tok.textDisabled;
  } else if ((opt->state & State_Active) == 0U) {
    textColor = tok.textMuted;
  }

  painter->setPen(textColor);
  const QFont oldFont = painter->font();
  if (!opt->font.defaultFamily().isEmpty()) {
    painter->setFont(opt->font);
  }
  const QFontMetrics font_metrics{painter->font()};
  const Qt::Alignment alignment = (opt->decorationPosition == QStyleOptionViewItem::Top)
                                      ? Qt::AlignHCenter | Qt::AlignTop
                                      : (opt->displayAlignment | Qt::AlignVCenter);
  if ((opt->features & QStyleOptionViewItem::WrapText) != 0U) {
    painter->drawText(textRect, static_cast<int>(alignment | Qt::TextWordWrap), opt->text);
  } else {
    painter->drawText(textRect, static_cast<int>(alignment),
                      font_metrics.elidedText(opt->text, opt->textElideMode, textRect.width()));
  }
  painter->setFont(oldFont);

  painter->restore();
}

// ── drawPrimitive ─────────────────────────────────────────────────────────────

void HoloniightStyle::drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                                    const QWidget* widget) const {
  const auto& tok = tokens();

  const auto drawArrow = [&](ArrowDirection direction) {
    const bool disabledTool =
        !option->state.testFlag(State_Enabled) && qobject_cast<const QToolButton*>(widget) != nullptr;
    paintArrow(painter, option->rect, direction, disabledTool ? tok.textDisabled : tok.textPrimary);
  };

  switch (element) {
    case PE_IndicatorCheckBox:
    case PE_IndicatorItemViewItemCheck:
      paintCheckboxIndicator(*option, painter);
      return;

    case PE_PanelButtonCommand:
      drawPanelButtonImpl(option, painter);
      return;

    case PE_PanelButtonTool:
      drawPanelToolButtonImpl(option, painter, widget);
      return;

    case PE_FrameDefaultButton: {
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing);
      painter->setPen(QPen{tok.borderFocus, 2});
      painter->setBrush(Qt::NoBrush);
      const QRectF frame_rect = option->rect.adjusted(-1, -1, 1, 1);
      painter->drawRoundedRect(frame_rect, controlRadius(frame_rect), controlRadius(frame_rect));
      painter->restore();
      return;
    }

    case PE_Frame:
      drawFrameImpl(option, painter, widget);
      return;

    case PE_FrameLineEdit: {
      if (isFramelessComboEditor(widget)) {
        return;
      }
      const bool focused = (option->state & State_HasFocus) != 0U;
      const qreal borderWidth = 1.0;
      drawInputPanel(painter, option->rect, option->palette.color(QPalette::Base),
                     focused ? tok.borderFocus : tok.borderPassive, borderWidth);
      return;
    }

    case PE_FrameTabWidget: {
      drawPlainFrame(painter, option->rect, tok.borderPassive);
      return;
    }

    case PE_FrameTabBarBase: {
      painter->save();
      painter->setPen(Qt::NoPen);
      painter->setBrush(tok.background);
      painter->drawRect(option->rect);
      painter->restore();
      return;
    }

    case PE_Widget:
    case PE_FrameWindow: {
      painter->save();
      painter->setPen(Qt::NoPen);
      painter->setBrush(option->palette.color(QPalette::Window));
      painter->drawRect(option->rect);
      painter->restore();
      return;
    }

    case PE_PanelToolBar: {
      painter->save();
      painter->setPen(Qt::NoPen);
      painter->setBrush(tok.background);
      painter->drawRect(option->rect);

      // Draw bottom separator line using fillRect to prevent clipping and ensure consistent thickness
      QRect borderRect = option->rect;
      borderRect.setTop(option->rect.bottom());
      borderRect.setHeight(1);
      painter->fillRect(borderRect, tok.borderPassive);

      painter->restore();
      return;
    }

    case PE_FrameMenu: {
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing, true);
      painter->setPen(QPen{tok.borderPassive, 1.0});
      painter->setBrush(Qt::NoBrush);
      const QRectF frame_rect = strokedRectInside(option->rect, 1.0);
      painter->drawPath(resolvedSurfacePath(frame_rect, Holonight::SurfaceRole::Menu));
      painter->restore();
      return;
    }

    case PE_PanelMenu: {
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing, true);
      painter->setPen(Qt::NoPen);
      painter->setBrush(tok.surfaceRaised);
      painter->drawPath(resolvedSurfacePath(QRectF{option->rect}, Holonight::SurfaceRole::Menu));
      painter->restore();

      painter->save();
      painter->setRenderHint(QPainter::Antialiasing, true);
      painter->setPen(QPen{tok.borderPassive, 1.0});
      painter->setBrush(Qt::NoBrush);
      const QRectF frame_rect = strokedRectInside(option->rect, 1.0);
      painter->drawPath(resolvedSurfacePath(frame_rect, Holonight::SurfaceRole::Menu));
      painter->restore();
      return;
    }

    case PE_PanelTipLabel: {
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing, true);
      painter->setBrush(tok.surfaceInverse);
      painter->setPen(QPen{tok.borderPassive, 1.0});
      const QRectF panel_rect = strokedRectInside(option->rect, 1.0);
      painter->drawPath(resolvedSurfacePath(panel_rect, Holonight::SurfaceRole::Tooltip));
      painter->restore();
      return;
    }

    case PE_PanelScrollAreaCorner: {
      painter->save();
      painter->setPen(Qt::NoPen);
      painter->setBrush(tok.background);
      painter->drawRect(option->rect);
      painter->restore();
      return;
    }

    case PE_FrameFocusRect: {
      painter->save();
      painter->setPen(QPen{tok.borderFocus, 1, Qt::DotLine});
      painter->setBrush(Qt::NoBrush);
      painter->drawRect(option->rect.adjusted(1, 1, -1, -1));
      painter->restore();
      return;
    }

    case PE_IndicatorArrowDown:
      drawArrow(ArrowDirection::Down);
      return;
    case PE_IndicatorArrowUp:
      drawArrow(ArrowDirection::Up);
      return;
    case PE_IndicatorArrowLeft:
      drawArrow(ArrowDirection::Left);
      return;
    case PE_IndicatorArrowRight:
      drawArrow(ArrowDirection::Right);
      return;

    case PE_IndicatorBranch: {
      const bool hasChildren = (option->state & State_Children) != 0U;
      const bool expanded = (option->state & State_Open) != 0U;
      if (hasChildren) {
        paintArrow(painter, option->rect, expanded ? ArrowDirection::Down : ArrowDirection::Right, tok.textMuted);
      }
      return;
    }

    case PE_IndicatorHeaderArrow: {
      const auto* hOpt = qstyleoption_cast<const QStyleOptionHeader*>(option);
      const bool sortDown = (hOpt != nullptr) && (hOpt->sortIndicator == QStyleOptionHeader::SortDown);
      paintArrow(painter, option->rect, sortDown ? ArrowDirection::Down : ArrowDirection::Up, tok.textPrimary);
      return;
    }

    case PE_IndicatorToolBarSeparator: {
      painter->save();
      painter->setPen(tok.borderPassive);
      const int centerX = option->rect.center().x();
      painter->drawLine(centerX, option->rect.top() + 4, centerX, option->rect.bottom() - 4);
      painter->restore();
      return;
    }

    case PE_PanelItemViewItem:
      drawPanelItemViewImpl(option, painter);
      return;

    // Item painting owns the fill; views can invoke both row and item paths.
    // Painting here too would composite the translucent selection twice.
    case PE_PanelItemViewRow:
      return;

    case PE_PanelLineEdit: {
      if (isFramelessComboEditor(widget)) {
        return;
      }
      const bool focused = (option->state & State_HasFocus) != 0U;
      const bool enabled = (option->state & State_Enabled) != 0U;
      const int borderWidth = 1;
      QColor border = tok.borderPassive;
      if (focused) {
        border = tok.borderFocus;
      } else if (!enabled) {
        border = tok.borderPassive;  // TODO(borderUrgent): if error state added, use tok.borderUrgent here
      }
      drawInputPanel(painter, option->rect, option->palette.color(QPalette::Base), border, borderWidth);
      return;
    }

    case PE_FrameGroupBox: {
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing);
      painter->setPen(QPen{tok.borderPassive, 1});
      painter->setBrush(Qt::NoBrush);
      const QRectF frame_rect = strokedRectInside(option->rect, 1.0);
      painter->drawRoundedRect(frame_rect, controlRadius(frame_rect), controlRadius(frame_rect));
      painter->restore();
      return;
    }

    case PE_PanelStatusBar: {
      painter->save();
      painter->setPen(Qt::NoPen);
      painter->setBrush(tok.surfaceElevated);
      painter->drawRect(option->rect);
      painter->restore();
      drawPlainFrame(painter, option->rect, tok.borderPassive);
      return;
    }

    case PE_FrameStatusBarItem: {
      painter->save();
      painter->setPen(Qt::NoPen);
      painter->setBrush(tok.surfaceElevated);
      painter->drawRect(option->rect);
      painter->restore();
      drawPlainFrame(painter, option->rect, tok.borderPassive);
      return;
    }

    default:
      break;
  }

  QProxyStyle::drawPrimitive(element, option, painter, widget);
}

// ── drawComplexControl ────────────────────────────────────────────────────────

void HoloniightStyle::drawComplexControl(ComplexControl control, const QStyleOptionComplex* option, QPainter* painter,
                                         const QWidget* widget) const {
  switch (control) {
    case CC_ScrollBar:
      drawScrollBarImpl(option, painter, widget);
      return;
    case CC_ComboBox: {
      const auto* opt = qstyleoption_cast<const QStyleOptionComboBox*>(option);
      if (opt == nullptr) {
        break;
      }
      const auto& tok = tokens();
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing);
      const bool focused = (opt->state & State_HasFocus) != 0U;
      const bool hovered = (opt->state & State_MouseOver) != 0U;
      const bool enabled = (opt->state & State_Enabled) != 0U;
      const int borderWidth = 1;
      const QColor fill = hovered ? tok.surfaceHover : tok.surface;
      QColor border = tok.borderPassive;
      if (focused) {
        border = tok.borderFocus;
      } else if (!enabled) {
        border = tok.borderPassive;  // TODO(borderUrgent): if error state added, use tok.borderUrgent here
      }
      painter->setBrush(fill);
      painter->setPen(QPen{border, static_cast<qreal>(borderWidth)});
      const QRectF frame_rect = opt->rect.adjusted(borderWidth, borderWidth, -borderWidth, -borderWidth);
      painter->drawRoundedRect(frame_rect, controlRadius(frame_rect), controlRadius(frame_rect));
      const QRect arrowRect = subControlRect(CC_ComboBox, opt, SC_ComboBoxArrow, widget);
      paintArrow(painter, arrowRect, ArrowDirection::Down, enabled ? tok.textPrimary : tok.textDisabled);
      painter->restore();
      return;
    }
    case CC_Slider:
      drawSliderImpl(option, painter, widget);
      return;
    case CC_SpinBox:
      drawSpinBoxImpl(option, painter, widget);
      return;
    case CC_ToolButton:
      drawToolButtonImpl(option, painter, widget);
      return;
    case CC_GroupBox:
      drawGroupBoxImpl(option, painter, widget);
      return;
    default:
      break;
  }

  QProxyStyle::drawComplexControl(control, option, painter, widget);
}

QRect HoloniightStyle::scrollBarGrooveRect(QRect rect, bool horizontal) {
  return rect.adjusted(horizontal ? 2 : 1, horizontal ? 1 : 2, horizontal ? -2 : -1, horizontal ? -1 : -2);
}

QRect HoloniightStyle::subControlRect(ComplexControl control, const QStyleOptionComplex* option, SubControl subControl,
                                      const QWidget* widget) const {
  if (const auto rect = editableComboRect(control, option, subControl)) {
    return *rect;
  }
  if (control == CC_ScrollBar) {
    const auto* opt = qstyleoption_cast<const QStyleOptionSlider*>(option);
    if (opt == nullptr) {
      return {};
    }
    const bool horizontal = opt->orientation == Qt::Horizontal;
    const QRect grooveRect = scrollBarGrooveRect(option->rect, horizontal);
    if (subControl == SC_ScrollBarGroove || subControl == SC_ScrollBarAddPage || subControl == SC_ScrollBarSubPage) {
      return grooveRect;
    }
    if (subControl == SC_ScrollBarAddLine || subControl == SC_ScrollBarSubLine || subControl == SC_ScrollBarFirst ||
        subControl == SC_ScrollBarLast) {
      return {};
    }
    if (subControl == SC_ScrollBarSlider) {
      const int range = (std::max)(0, opt->maximum - opt->minimum);
      const int pageStep = (std::max)(1, opt->pageStep);
      const int span = horizontal ? grooveRect.width() : grooveRect.height();
      const int minSliderLength = pixelMetric(PM_ScrollBarSliderMin, opt, widget);
      int sliderLength = range == 0 ? span : (span * pageStep) / (range + pageStep);
      sliderLength = std::clamp(sliderLength, (std::min)(minSliderLength, span), span);

      const int available = (std::max)(0, span - sliderLength);
      const int sliderPos = range == 0 ? 0 : (available * (opt->sliderPosition - opt->minimum)) / range;
      QRect handleRect = grooveRect;
      if (horizontal) {
        handleRect.setLeft(grooveRect.left() + sliderPos);
        handleRect.setWidth(sliderLength);
        return handleRect.adjusted(0, 1, 0, -1);
      }
      handleRect.setTop(grooveRect.top() + sliderPos);
      handleRect.setHeight(sliderLength);
      return handleRect.adjusted(1, 0, -1, 0);
    }
  }
  return QProxyStyle::subControlRect(control, option, subControl, widget);
}

void HoloniightStyle::drawScrollBarImpl(const QStyleOptionComplex* option, QPainter* painter,
                                        const QWidget* widget) const {
  const auto* opt = qstyleoption_cast<const QStyleOptionSlider*>(option);
  if (opt == nullptr) {
    return;
  }
  const auto& tok = tokens();
  const bool horizontal = opt->orientation == Qt::Horizontal;
  const QRect grooveRect = scrollBarGrooveRect(option->rect, horizontal);
  if (!grooveRect.isValid()) {
    return;
  }

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setPen(Qt::NoPen);
  painter->setBrush(tok.surface);
  painter->drawRect(option->rect);

  QRect trackRect = grooveRect;
  if (horizontal) {
    trackRect.setHeight(4);
    trackRect.moveCenter({grooveRect.center().x(), grooveRect.center().y()});
  } else {
    trackRect.setWidth(4);
    trackRect.moveCenter({grooveRect.center().x(), grooveRect.center().y()});
  }
  painter->setBrush(tok.surface);
  painter->drawRoundedRect(trackRect, kRadiusTight, kRadiusTight);

  const QRect handleRect = subControlRect(CC_ScrollBar, opt, SC_ScrollBarSlider, widget);

  QColor handleColor = tok.borderPassive;
  if (((opt->state & State_Sunken) != 0U) && ((opt->activeSubControls & SC_ScrollBarSlider) != 0U)) {
    handleColor = tok.primaryPressed;
  } else if (((opt->state & State_MouseOver) != 0U) || ((opt->activeSubControls & SC_ScrollBarSlider) != 0U)) {
    handleColor = tok.primaryHover;
  }
  painter->setBrush(handleColor);
  painter->drawRoundedRect(handleRect, controlRadius(handleRect), controlRadius(handleRect));
  painter->restore();
}

void HoloniightStyle::drawSliderImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto* opt = qstyleoption_cast<const QStyleOptionSlider*>(option);
  if (opt == nullptr) {
    return;
  }
  const auto& tok = tokens();
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  const bool horizontal = opt->orientation == Qt::Horizontal;
  const QRect grooveRect = subControlRect(CC_Slider, opt, SC_SliderGroove, widget);
  const QRect handleRect = subControlRect(CC_Slider, opt, SC_SliderHandle, widget);

  painter->setPen(Qt::NoPen);
  painter->setBrush(tok.borderPassive);
  if (horizontal) {
    const QRect fullGroove{grooveRect.left(), grooveRect.center().y() - 2, grooveRect.width(), 4};
    painter->drawRoundedRect(fullGroove, kRadiusTight, kRadiusTight);
    painter->setBrush(tok.primary);
    const QRect filledGroove{grooveRect.left(), grooveRect.center().y() - 2,
                             handleRect.center().x() - grooveRect.left(), 4};
    if (filledGroove.width() > 0) {
      painter->drawRoundedRect(filledGroove, kRadiusTight, kRadiusTight);
    }
  } else {
    const QRect fullGroove{grooveRect.center().x() - 2, grooveRect.top(), 4, grooveRect.height()};
    painter->drawRoundedRect(fullGroove, kRadiusTight, kRadiusTight);
    painter->setBrush(tok.primary);
    const int filledTop = handleRect.center().y();
    const QRect filledGroove{grooveRect.center().x() - 2, filledTop, 4, grooveRect.bottom() - filledTop};
    if (filledGroove.height() > 0) {
      painter->drawRoundedRect(filledGroove, kRadiusTight, kRadiusTight);
    }
  }

  const bool pressed = (opt->state & State_Sunken) != 0U;
  const bool hovered = (opt->state & State_MouseOver) != 0U;
  QColor handleColor = tok.primary;
  if (pressed) {
    handleColor = tok.primaryPressed;
  } else if (hovered) {
    handleColor = tok.primaryHover;
  }
  painter->setBrush(handleColor);
  painter->setPen(QPen{tok.borderPassive, 1});
  painter->drawEllipse(handleRect.adjusted(1, 1, -1, -1));
  painter->restore();
}

void HoloniightStyle::drawSpinBoxImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto* opt = qstyleoption_cast<const QStyleOptionSpinBox*>(option);
  if (opt == nullptr) {
    return;
  }
  const auto& tok = tokens();
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  const bool focused = (opt->state & State_HasFocus) != 0U;
  const bool enabled = (opt->state & State_Enabled) != 0U;
  const int borderWidth = 1;
  QColor border = tok.borderPassive;
  if (focused) {
    border = tok.borderFocus;
  } else if (!enabled) {
    border = tok.borderPassive;  // TODO(borderUrgent): if error state added, use tok.borderUrgent here
  }
  painter->setBrush(tok.surface);
  painter->setPen(QPen{border, static_cast<qreal>(borderWidth)});
  const QRectF frame_rect = opt->rect.adjusted(borderWidth, borderWidth, -borderWidth, -borderWidth);
  const qreal radius = controlRadius(frame_rect);
  painter->drawRoundedRect(frame_rect, radius, radius);

  QPainterPath clipPath;
  clipPath.addRoundedRect(frame_rect, radius, radius);
  painter->setClipPath(clipPath);

  const QRect upRect = subControlRect(CC_SpinBox, opt, SC_SpinBoxUp, widget);
  painter->setPen(QPen{tok.borderPassive, 1});
  painter->drawLine(upRect.left(), opt->rect.top() + 2, upRect.left(), opt->rect.bottom() - 2);

  const bool upHovered = (opt->activeSubControls & SC_SpinBoxUp) != 0U;
  const bool downHovered = (opt->activeSubControls & SC_SpinBoxDown) != 0U;
  const QRect downRect = subControlRect(CC_SpinBox, opt, SC_SpinBoxDown, widget);
  const QColor idleBg = enabled ? tok.surface : tok.background;
  painter->setPen(Qt::NoPen);
  painter->setBrush(upHovered ? tok.primary : idleBg);
  painter->drawRect(upRect.adjusted(1, 1, -1, 0));
  painter->setBrush(downHovered ? tok.primary : idleBg);
  painter->drawRect(downRect.adjusted(1, 0, -1, -1));

  const QColor arrowColor = enabled ? tok.textPrimary : tok.textDisabled;
  paintArrow(painter, upRect, ArrowDirection::Up, arrowColor);
  paintArrow(painter, downRect, ArrowDirection::Down, arrowColor);
  painter->restore();
}

void HoloniightStyle::drawToolButtonImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto* opt = qstyleoption_cast<const QStyleOptionToolButton*>(option);
  if (opt == nullptr) {
    return;
  }
  const auto& tok = tokens();
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  const bool hovered = (opt->state & State_MouseOver) != 0U;
  const bool pressed = (opt->state & State_Sunken) != 0U;
  const bool checked = (opt->state & State_On) != 0U;
  const bool focused = (opt->state & State_HasFocus) != 0U;
  const bool flat = isFlatAutoRaiseToolButton(opt, widget);

  const bool split = opt->features.testFlag(QStyleOptionToolButton::MenuButtonPopup);
  // Use the same mirrored subcontrols as Fusion's hit test and QToolButton's popup handling.
  const QRect mainRect = split ? subControlRect(CC_ToolButton, opt, SC_ToolButton, widget) : opt->rect;
  const QRect menuRect = split ? subControlRect(CC_ToolButton, opt, SC_ToolButtonMenu, widget) : QRect{};
  const QRectF panel_rect = opt->rect.adjusted(1, 1, -1, -1);
  const auto drawPart = [&](const QRect& rect, bool active, bool partChecked) {
    if (!partChecked && !(active && (pressed || hovered))) {
      return;
    }
    painter->save();
    painter->setClipRect(rect, Qt::IntersectClip);
    painter->setPen(Qt::NoPen);
    painter->setBrush(toolButtonFill(tok, opt->state, partChecked));
    painter->drawRoundedRect(panel_rect, controlRadius(panel_rect), controlRadius(panel_rect));
    painter->restore();
  };
  drawPart(mainRect, !split || opt->activeSubControls.testFlag(SC_ToolButton), checked);
  if (split) {
    drawPart(menuRect, opt->activeSubControls.testFlag(SC_ToolButtonMenu), false);
  }

  const bool keyboardFocus = opt->state.testFlag(State_Enabled) && opt->state.testFlag(State_KeyboardFocusChange);
  if (focused && (!flat || keyboardFocus)) {
    // Keep the solid keyboard ring inside the flat panel, aligned to pixel edges at 1x.
    const QRectF ring = flat ? panel_rect.adjusted(0.5, 0.5, -0.5, -0.5) : panel_rect;
    painter->setPen(QPen{tok.borderFocus, 1, flat ? Qt::SolidLine : Qt::DashLine});
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(ring, controlRadius(ring), controlRadius(ring));
  }

  if (split) {
    const int divider = opt->direction == Qt::RightToLeft ? menuRect.right() : menuRect.left();
    painter->setPen(QPen{tok.borderPassive, 1});
    painter->drawLine(divider, opt->rect.top() + 3, divider, opt->rect.bottom() - 3);
    paintArrow(painter, menuRect, ArrowDirection::Down,
               opt->state.testFlag(State_Enabled) ? tok.textPrimary : tok.textDisabled);
  }
  painter->restore();
  QStyleOptionToolButton label = *opt;
  label.rect = mainRect;
  if (split && !opt->activeSubControls.testFlag(SC_ToolButton)) {
    label.state &= ~(State_MouseOver | State_Sunken);
  }
  drawControl(CE_ToolButtonLabel, &label, painter, widget);
}

void HoloniightStyle::drawGroupBoxImpl(const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  const auto* opt = qstyleoption_cast<const QStyleOptionGroupBox*>(option);
  if (opt == nullptr) {
    return;
  }
  const auto& tok = tokens();
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  const QRect frameRect = subControlRect(CC_GroupBox, opt, SC_GroupBoxFrame, widget);
  painter->setPen(QPen{tok.borderPassive, 1});
  painter->setBrush(Qt::NoBrush);
  const QRectF control_rect = frameRect.adjusted(0, 0, -1, -1);
  painter->drawRoundedRect(control_rect, controlRadius(control_rect), controlRadius(control_rect));

  const QRect labelRect = subControlRect(CC_GroupBox, opt, SC_GroupBoxLabel, widget);
  painter->setPen(Qt::NoPen);
  painter->setBrush(tok.surface);
  painter->drawRect(labelRect.adjusted(-2, 0, 2, 0));
  painter->setPen(tok.textPrimary);
  painter->drawText(labelRect, Qt::AlignVCenter | Qt::AlignLeft, opt->text);

  if ((opt->subControls & SC_GroupBoxCheckBox) != 0U) {
    QStyleOptionButton checkOpt;
    checkOpt.palette = opt->palette;
    checkOpt.direction = opt->direction;
    checkOpt.rect = subControlRect(CC_GroupBox, opt, SC_GroupBoxCheckBox, widget);
    checkOpt.state = opt->state;
    drawPrimitive(PE_IndicatorCheckBox, &checkOpt, painter, widget);
  }
  painter->restore();
}

// ── sizeFromContents ──────────────────────────────────────────────────────────

QSize HoloniightStyle::sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& size,
                                        const QWidget* widget) const {
  switch (type) {
    case CT_ComboBox: {
      int width = size.width();
      const auto* combo = qstyleoption_cast<const QStyleOptionComboBox*>(option);
      if (combo != nullptr && combo->editable) {
        // Qt can cache the empty hint when installing the editor, before the first item arrives.
        const auto* box = qobject_cast<const QComboBox*>(widget);
        if (box != nullptr && box->count() == 0) {
          width += combo->fontMetrics.averageCharWidth();
        }
        // Qt's model hint can be narrower than the editor's text advance. The icon occupies
        // a leading text margin inside the editor, including Qt's four-pixel gap.
        const int icon = combo->currentIcon.isNull() ? 0 : combo->iconSize.width() + 4;
        width = std::max(width, combo->fontMetrics.horizontalAdvance(combo->currentText) + icon);
        // QLineEdit keeps two pixels on either side of the text, plus room for the caret.
        width += 4 + pixelMetric(PM_TextCursorWidth, option, widget) + 1;
      }
      return {width + kComboArrowWidth + (2 * kComboInset), std::max(size.height() + (2 * kComboInset), 32)};
    }
    case CT_LineEdit: {
      QSize hint = QProxyStyle::sizeFromContents(type, option, size, widget);
      if (!isFramelessComboEditor(widget)) {
        hint.setWidth(size.width() + (2 * kLineEditInset));
      }
      return hint;
    }
    case CT_SpinBox: {
      const auto* spin = qstyleoption_cast<const QStyleOptionSpinBox*>(option);
      if (spin == nullptr) {
        break;
      }
      // Measure the frame and optional stepper column using the actual editor layout.
      QStyleOptionSpinBox probe = *spin;
      const int height = std::max(size.height() + 8, 32);
      probe.rect = QRect{0, 0, size.width() + height, height};
      const QRect field = subControlRect(CC_SpinBox, &probe, SC_SpinBoxEditField, widget);
      return {size.width() + probe.rect.width() - field.width() + (2 * kLineEditInset), height};
    }
    default:
      break;
  }
  return QProxyStyle::sizeFromContents(type, option, size, widget);
}

// ── subElementRect ────────────────────────────────────────────────────────────

QRect HoloniightStyle::subElementRect(SubElement element, const QStyleOption* option, const QWidget* widget) const {
  if (element == SE_LineEditContents) {
    if (isFramelessComboEditor(widget)) {
      return option->rect;
    }
    return option->rect.adjusted(kLineEditInset, 0, -kLineEditInset, 0);
  }
  return QProxyStyle::subElementRect(element, option, widget);
}
