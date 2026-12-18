/****************************************************************************
**                                                                         **
** Copyright (C) 2009-2014 Victor Zinkevich. All rights reserved.          **
** Contact: vicking@yandex.ru                                              **
**                                                                         **
** This file is part of the Algorithm Flowchart Editor project.            **
**                                                                         **
** This file may be used under the terms of the GNU                        **
** General Public License versions 2.0 or 3.0 as published by the Free     **
** Software Foundation and appearing in the file LICENSE included in       **
** the packaging of this file.                                             **
** You can find license at http://www.gnu.org/licenses/gpl.html            **
**                                                                         **
****************************************************************************/

#include "zvflowchart.h"
#include <QtGui>
#include <QDomDocument>
#include <QApplication>

QFlowChart::QFlowChart(QWidget *pObj /* = 0 */)
    : QWidget(pObj), fZoom(1), fMultiInsert(false)
{
  fStyle.setNormalBackground(palette().color(QPalette::Base));
  fStyle.setNormalForeground(palette().color(QPalette::Text));
  fStyle.setSelectedBackground(palette().color(QPalette::Highlight));
  fStyle.setSelectedForeground(palette().color(QPalette::HighlightedText));
  fBuffer = QString();
  fTargetPoint = QInsertionPoint();
  fStatus = Display;
  fRoot = new QBlock();
  root()->setFlowChart(this);
  clear();
}

QFlowChart::~QFlowChart()
{
  delete fRoot;
}

void QFlowChart::makeUndo()
{
  QString state = toString();
  undoStack.push(state);
  redoStack.clear();
  emit modified();
}
bool QFlowChart::canUndo() const
{
  return !undoStack.isEmpty();
}

bool QFlowChart::canRedo() const
{
  return !redoStack.isEmpty();
}

bool QFlowChart::canPaste() const
{
  QDomDocument doc;
  QClipboard *clp = QApplication::clipboard();
  QString aBuffer = clp->text();
  return doc.setContent(aBuffer, false);
}

void QFlowChart::makeChanged()
{
  // The user may have edited a caption or changed a jump.
  realignObjects();
}

void QFlowChart::undo()
{
  if (!undoStack.isEmpty())
  {
    QString state = toString();
    redoStack.push(state);
    state = undoStack.pop();
    fromString(state);
    emit modified();
  }
}


void QFlowChart::redo()
{
  if (!redoStack.isEmpty())
  {
    QString state = toString();
    undoStack.push(state);
    state = redoStack.pop();
    fromString(state);
    emit modified();
  }
}


void QFlowChart::clear()
{
    fActiveBlock = 0;
    root()->clear();
    root()->attributes.clear();
    root()->setType("algorithm");
    QBlock *branch = new QBlock();
    branch->setType("branch");
    branch->isBranch = true;
    root()->append(branch);
    branch->setFlowChart(root()->flowChart());

    realignObjects();
}

void QFlowChart::selectAll()
{
  fActiveBlock = root();
  emit changed();
  update();
}

void QFlowChart::deselectAll()
{
    fActiveBlock = 0;
    emit changed();
    update();
}

void QFlowChart::paintEvent(QPaintEvent *pEvent)
{
    QPainter canvas(this);
    pEvent->accept();
    canvas.setClipRect(pEvent->rect());
    canvas.setRenderHint(QPainter::Antialiasing, true);
    paintTo(&canvas);
}

void QFlowChart::paintTo(QPainter *canvas)
{
    if (root())
    {
      root()->paint(canvas);
      if (status() == Insertion)
      {
        QFlowChartStyle st = chartStyle();
        for (int i = 0; i < insertionPoints.size(); ++i)
        {
          QInsertionPoint ip = insertionPoints.at(i);
          QPointF p = ip.point();
          canvas->setPen(QPen(st.normalForeground(), 2 * zoom()));
          canvas->setBrush(st.normalForeground());
          canvas->drawEllipse(p, 3 * zoom(), 3 * zoom());
        }
        if (!targetPoint().isNull())
        {
          QPointF p = targetPoint().point();
          canvas->setPen(QPen(st.selectedBackground(), 2 * zoom()));
          canvas->setBrush(st.selectedBackground());
          canvas->drawEllipse(p, 7 * zoom(), 7 * zoom());
        }
      }
    }
}

QDomDocument QFlowChart::document() const
{
  QDomDocument doc("AFC");
  QDomElement r = root()->xmlNode(doc);
  doc.appendChild(r);
  return doc;
}

QBlock * QFlowChart::root() const
{
  return fRoot;
}

QBlock * QFlowChart::activeBlock() const
{
  return fActiveBlock;
}

void QFlowChart::setZoom(const double aZoom)
{
  if (!(aZoom > 0) || !qIsFinite(aZoom)) return;
  fZoom = aZoom;
  realignObjects();
  emit zoomChanged(aZoom);
}

void QFlowChart::setStatus(int aStatus)
{
  fStatus = aStatus;
  if (status() == Insertion)
  {
    setMouseTracking(true);
    regeneratePoints();
    update();
  }
  else
  {
    fTargetPoint = QInsertionPoint();
    setMouseTracking(false);
  }
  emit statusChanged();
  emit changed();
}

void QFlowChart::deleteActiveBlock()
{
  if (activeBlock())
  {
    makeUndo();
    QBlock *tmp = activeBlock();
    fActiveBlock = 0;
    deleteBlock(tmp);
    emit changed();
  }
}
void QFlowChart::realignObjects()
{
  if(root())
  {
    makeBackwardCompatibility();
    root()->adjustSize(zoom());
    root()->adjustPosition(0,0);
    resize(qCeil(root()->width), qCeil(root()->height));
    fTargetPoint = QInsertionPoint();
    insertionPoints.clear();
    if (status() == Insertion)
      regeneratePoints();
    emit changed();
    update();
  }
}

void QFlowChart::makeBackwardCompatibility() {
    if(root()) {
        root()->makeBackwardCompatibility();
    }
}


void QFlowChart::setBuffer(const QString & aBuffer)
{
  QDomDocument doc;
  if(doc.setContent(aBuffer, false))
  {
    fBuffer = aBuffer;
  }
  else
  {
    fBuffer = QString();
  }
}

double QFlowChart::zoom() const
{
  return fZoom;
}

void QFlowChart::mousePressEvent(QMouseEvent *pEvent)
{
  if (status() == Selectable)
  {
    QBlock *block = root()->blockAt(pEvent->x(), pEvent->y());
    if (block)
    {
      if (block->isActive() && ((pEvent->modifiers() & Qt::ControlModifier) != 0))
      {
        if(activeBlock()->parent)
        {
          fActiveBlock = activeBlock()->parent;
        }
        else
        {
          fActiveBlock = block;
        }
      }
      else
      {
        if(block->parent !=0 && block->isBranch)
        {
          fActiveBlock = block->parent;
        }
        else
          fActiveBlock = block;

      }
      emit changed();
      update();
    }
  }
  else if(status() == Insertion)
  {
    QPoint mp = pEvent->pos();
    QInsertionPoint ip = getNearistPoint(mp.x(), mp.y());
    fTargetPoint = ip;
    if(!ip.isNull() && !buffer().isEmpty())
    {
      QDomDocument doc;
      if(doc.setContent(buffer(), false))
      {
        QDomElement algorithm = doc.firstChildElement("algorithm");
        QBlock *branch = ip.branch();
        if(branch)
        {
          makeUndo();
          branch->insertXmlTree(ip.index(), algorithm);
          fActiveBlock = 0;
          realignObjects();
        }
      }
    }
    if (!multiInsert()) setStatus(Selectable);
  }
}

void QFlowChart::mouseDoubleClickEvent(QMouseEvent * event)
{
  if(status() == Selectable && event->modifiers() == Qt::NoModifier)
  {
    QBlock *block = root()->blockAt(event->x(), event->y());
    if (block)
    {
      emit changed();
      emit editBlock(block);
    }
  }
}

void QFlowChart::mouseMoveEvent(QMouseEvent *pEvent)
{
  if(status() == Insertion)
  {
    QPoint mp = pEvent->pos();
    QInsertionPoint ip = getNearistPoint(mp.x(), mp.y());
    fTargetPoint = ip;
    repaint();
  }
}

QSize QFlowChart::sizeHint() const
{
  if (root())
  {
    return QSize(root()->width, root()->height);
  }
  else return QSize();

}

void QFlowChart::deleteBlock(QBlock *aBlock)
{
  if (aBlock == root())
  {
    for(int i = 0; i < aBlock->items.size(); ++i)
    {
      aBlock->item(i)->clear();
    }
    realignObjects();
  }
  else if (aBlock->isBranch)
  {
    aBlock->clear();
    realignObjects();
  }
  else
  {
    delete aBlock;
    realignObjects();
  }
  emit changed();
}

QInsertionPoint QFlowChart::getNearistPoint(int x, int y) const
{
  QInsertionPoint result;
  if (insertionPoints.size() > 0)
  {
    result = insertionPoints.at(0);
    double len = calcLength(result.point(), QPointF(x, y));
    for (int i = 0; i < insertionPoints.size(); ++i)
    {
      QInsertionPoint ip = insertionPoints.at(i);
      double tmp = calcLength(ip.point(), QPointF(x, y));
      if (tmp < len)
      {
        result = ip;
        len = tmp;
      }
    }
  }
  return result;
}

void QFlowChart::regeneratePoints()
{
  insertionPoints.clear();
  if(root())
  {
    generatePoints(root());
  }
}

void QFlowChart::generatePoints(QBlock *aBlock)
{
  if(aBlock->isBranch)
  {
    double x = aBlock->x + aBlock->width / 2.0;
    for (int i = 0; i < aBlock->items.size(); ++i)
    {
      double y = aBlock->item(i)->y;
      QInsertionPoint p;
      p.setBranch(aBlock);
      p.setPoint(QPointF(x, y));
      p.setIndex(i);
      insertionPoints.append(p);
      generatePoints(aBlock->item(i));
    }
    QInsertionPoint p;
    p.setBranch(aBlock);
    if(aBlock->items.size() == 0)
      p.setPoint(QPointF(x, aBlock->y + aBlock->height / 2));
    else
      p.setPoint(QPointF(x, aBlock->y + aBlock->height));
    p.setIndex(aBlock->items.size());
    insertionPoints.append(p);
  }
  else
  {
    for (int i = 0; i < aBlock->items.size(); ++i)
    {
      generatePoints(aBlock->item(i));
    }
  }
}

double QFlowChart::calcLength(const QPointF & p1, const QPointF & p2)
{
  return (p1.x() - p2.x()) * (p1.x() - p2.x()) + (p1.y() - p2.y()) * (p1.y() - p2.y());
}
void QFlowChart::setChartStyle(const QFlowChartStyle & aStyle)
{
  fStyle = aStyle;
  emit changed();
  update();
}

void QFlowChart::drawBottomArrow(QPainter *canvas, const QPointF & aPoint, const QSizeF & aSize)
{
  QVector<QPointF> arrow;
  arrow << QPointF(aPoint.x() - aSize.width()/2.0, aPoint.y()-aSize.height()) <<
      aPoint << aPoint << QPointF(aPoint.x() + aSize.width()/2.0, aPoint.y()-aSize.height());
  canvas->drawLines(arrow);
}

QString QFlowChart::toString()
{
  return document().toString(2);
}

void QFlowChart::fromString(const QString & str)
{
  QDomDocument doc;
  if (doc.setContent(str, false) && !doc.firstChildElement("algorithm").firstChildElement("branch").isNull())
  {
    fActiveBlock = 0;
    root()->setXmlNode(doc.firstChildElement("algorithm"));
    realignObjects();
  }
}

void QFlowChart::drawRightArrow(QPainter *canvas, const QPointF & aPoint, const QSizeF & aSize)
{
  QVector<QPointF> arrow;
  arrow << QPointF(aPoint.x() - aSize.width(), aPoint.y()-aSize.height()/2);
  arrow << aPoint;
  arrow << aPoint;
  arrow << QPointF(aPoint.x() - aSize.width(), aPoint.y()+aSize.height()/2);
  canvas->drawLines(arrow);
}


/******************************** QBlock ***********************************/


QBlock::QBlock() : exits(Next), loopNumber(0)
{
  parent = 0;
  isBranch = false;
  attributes.clear();
  items.clear();
  fFlowChart = NULL;
  x = 0;
  y = 0;
  width = 0;
  height = 0;
  parent = NULL;
  topMargin = 0;
  bottomMargin = 0;
  leftMargin = 0;
  rightMargin = 0;
}

QBlock::QBlock(const QString &aType) : exits(Next), loopNumber(0)
{
    parent = 0;
    isBranch = false;
    attributes.clear();
    items.clear();
    fFlowChart = NULL;
    x = 0;
    y = 0;
    width = 0;
    height = 0;
    parent = NULL;
    topMargin = 0;
    bottomMargin = 0;
    leftMargin = 0;
    rightMargin = 0;

    setType(aType);
}

QBlock::~QBlock()
{
  if(parent != 0)
    parent->remove(this);
  clear();
}

void QBlock::makeBackwardCompatibility() {

    // it supports obsoletted attributes t1, t2, ..., t8
    // and converts to attribute vars with comma delemited values
    // versions before 0.9.7
    if(type() == "io" || type() == "ou") {
        QStringList sl;
        for(int i = 1; i <= 8; ++i) {
            QString attr = QString("t%1").arg(i);
            if(attributes.value(attr, "") != "")
                sl << attributes.value(attr, "");
            attributes.remove(attr);
        }
        if(!sl.empty()) {
            QString vars = sl.join(",");
            attributes.insert("vars", vars);
        }
    }

    if(type() == "algorithm") {
        attributes.insert("version", AFC_VERSION);
    }

    for(int i = 0; i < items.size(); ++i) {
        items.at(i)->makeBackwardCompatibility();
    }
}

//QBlock::QBlock(const QBlock & aBlock)
//{
//  x = aBlock.x;
//  y = aBlock.y;
//  width = aBlock.width;
//  height = aBlock.height;
//  branches = aBlock.branches;
//  attributes = aBlock.attributes;
//}

QBlock * QBlock::root()
{
  if (parent == 0)
  {
    return this;
  }
  else
  {
    return parent->root();
  }
}



int QBlock::index()
{

  if(parent == 0) return -1;
  else return parent->items.indexOf(this);
}

void QBlock::insert(int newIndex, QBlock *aBlock)
{
  if (aBlock->parent != 0)
  {
    aBlock->parent->remove(aBlock);
  }
  if (newIndex < 0 || newIndex >= items.size())
    items.append(aBlock);
  else
    items.insert(newIndex, aBlock);
  aBlock->parent = this;
  aBlock->setFlowChart(flowChart());
}

void QBlock::remove(QBlock *aBlock)
{
  items.removeAll(aBlock);
  aBlock->parent = 0;
  aBlock->setFlowChart(0);
}

void QBlock::append(QBlock *aBlock)
{
  insert(-1, aBlock);
}

void QBlock::deleteObject(int aIndex)
{
  QBlock *tmp = item(aIndex);
  if(tmp)
  {
    delete tmp;
  }
}


void QBlock::setItem(int aIndex, QBlock *aBlock)
{
  if(items.size() > aIndex && aIndex >= 0)
  {
    if (aBlock->parent != 0)
    {
      aBlock->parent->remove(aBlock);
    }
    QBlock *old = item(aIndex);
    old->parent = 0;
    items.replace(aIndex, aBlock);
  }
}

void QBlock::setFlowChart(QFlowChart * aFlowChart)
{
  fFlowChart = aFlowChart;
}

void QBlock::clear()
{
  while(!items.isEmpty())
  {
    QBlock *child = items.takeLast();
    child->parent = 0;
    delete child;
  }
  QString currentType = type();
  attributes.clear();
  setType(currentType);
  items.clear();
}

namespace {

QFont chartFont()
{
  QFont font("Tahoma");
  font.setPixelSize(13);
  return font;
}

// Wrap once at 100% so scrolling, zoom, SVG and print use identical line breaks.
// Keep the original text in attributes for editing, saving and code generation.
QSizeF wrapCaption(QString &text, qreal limit)
{
  QFont font = chartFont();
  QFontMetricsF metrics(font);
  QTextOption option;
  option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
  qreal width = 0;
  QStringList lines;
  const QStringList paragraphs = text.split('\n');
  for (const QString &paragraph : paragraphs)
  {
    QTextLayout layout(paragraph, font);
    layout.setTextOption(option);
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine())
    {
      line.setLineWidth(limit);
      width = qMax(width, line.naturalTextWidth());
      lines.append(paragraph.mid(line.textStart(), line.textLength()).trimmed());
    }
    layout.endLayout();
  }
  text = lines.join("\n");
  return QSizeF(qCeil(width), qCeil(qMax(metrics.height(), metrics.lineSpacing())) * lines.size());
}

} // namespace

bool QBlock::isLoop() const
{
  return type() == "for" || type() == "pre" || type() == "post";
}

QString QBlock::captionText() const
{
  if (type() == "assign")
    return QString("%1 := %2").arg(attributes.value("dest"), attributes.value("src"));
  if (type() == "io" || type() == "ou")
  {
    const QString vars = attributes.value("vars");
    return attributes.value("literal") == "1" ? vars : vars.split(',').join(", ");
  }
  if (type() == "for")
    return attributes.value("header", QString("%1 := %2...%3").arg(
        attributes.value("var"), attributes.value("from"), attributes.value("to")));
  if (type() == "if" || type() == "pre" || type() == "post")
    return attributes.value("cond") + "?";
  return attributes.value("text");
}

QBlock::Exit QBlock::returnExit() const
{
  // A final return has the same destination as normal completion. Its path
  // can use every enclosing decision's ordinary merge on the way to END.
  bool final = true, leftClear = true, rightClear = true;
  for (const QBlock *child = this; child->parent; child = child->parent)
  {
    const QBlock *outer = child->parent;
    if (outer->isLoop()) return ReturnLink;
    if (outer->isBranch && outer->items.last() != child) final = false;
    if (outer->type() == "if")
    {
      leftClear &= outer->items.first() == child;
      rightClear &= outer->items.last() == child;
    }
  }
  if (final) return Next;
  // Only take a side route if it cannot cross another branch or loop.
  if (leftClear) return ReturnLeft;
  if (rightClear) return ReturnRight;
  return ReturnLink;
}

void QBlock::adjustSize(const double z)
{
  double contentWidth = 0, contentHeight = 0;
  exits = Next;
  for (QBlock *child : items)
  {
    child->adjustSize(z);
    if (isBranch)
    {
      contentWidth = qMax(contentWidth, child->width);
      contentHeight += child->height;
      // Only the paths that still fall through can reach the next statement.
      if (exits & Next)
        exits = (exits & ~Next) | child->exits;
    }
    else
    {
      contentWidth += child->width;
      contentHeight = qMax(contentHeight, child->height);
    }
  }

  if (isBranch)
  {
    width = qMax(180 * z, contentWidth);
    height = qMax(16 * z, contentHeight);
    return;
  }

  leftMargin = rightMargin = 10 * z;
  if (type() == "algorithm" && items.size() == 1)
  {
    topMargin = 42 * z;
    const int paths = item(0)->exits;
    if (paths & SideReturns) leftMargin = rightMargin = 22 * z;
    bottomMargin = (56 + (paths & SideReturns ? 16 : 0) + (paths & ReturnLink ? 44 : 0)) * z;
  }
  else
  {
    const bool decision = type() == "if" || type() == "pre" || type() == "post";
    const bool io = type() == "io" || type() == "ou";
    caption = captionText();
    const QSizeF label = wrapCaption(caption, decision ? 152 : 228);
    // A diamond contains an axis-aligned rectangle half its width and height.
    const double pad = type() == "for" ? 68 : (io ? 72 : 24);
    shapeSize = QSizeF(qMax(120.0, label.width() * (decision ? 2 : 1) + pad),
                       qMax(60.0, label.height() * (decision ? 2 : 1) + 16)) * z;
    if (type() == "if" && items.size() == 2)
    {
      exits = item(0)->exits | item(1)->exits;
      topMargin = shapeSize.height() + 36 * z;
      bottomMargin = (exits & Next ? 20 : 4) * z;
      // The opposite branch's width determines the spacing to each elbow.
      const double smaller = qMin(item(0)->width, item(1)->width);
      contentWidth += qMax(0.0, shapeSize.width() + 72 * z - smaller);
    }
    else if (isLoop() && items.size() == 1)
    {
      const int paths = item(0)->exits;
      // Leave room for both the sides of the loop and the Yes/No labels.
      leftMargin = rightMargin = qMax(22 * z, (shapeSize.width() + 100 * z - contentWidth) / 2);
      if (type() == "post")
      {
        topMargin = 16 * z;
        if (paths & (Next | Continue))
          bottomMargin = (paths & Continue ? 48 : 16) * z + shapeSize.height()
              + (paths & Break ? 58 : 24) * z;
        else
          bottomMargin = (paths & Break ? 48 : 4) * z;
        if (!(paths & (Next | Break | Continue))) exits = 0;
      }
      else
      {
        topMargin = shapeSize.height() + 54 * z;
        bottomMargin = (paths & (Break | Continue) ? 76 : 38) * z;
      }
      exits |= paths & ReturnLink;
    }
    else
    {
      const QString jump = attributes.value("jump");
      if (jump == "return") exits = returnExit();
      if (jump == "break") exits = Break;
      if (jump == "continue") exits = Continue;
      topMargin = 16 * z;
      bottomMargin = (exits == Next ? 10 : (exits & SideReturns ? 28 : 60)) * z;
      contentWidth = shapeSize.width();
      contentHeight = shapeSize.height();
    }
  }

  width = leftMargin + contentWidth + rightMargin;
  height = topMargin + contentHeight + bottomMargin;
}

void QBlock::adjustPosition(const double ox, const double oy)
{
  int nextLoop = 1;
  place(ox, oy, nextLoop, 0);
}

void QBlock::place(double ox, double oy, int &nextLoop, int enclosingLoop)
{
  x = ox;
  y = oy;
  loopNumber = enclosingLoop;
  if (isLoop() && !items.isEmpty())
    loopNumber = (item(0)->exits & (Break | Continue)) ? nextLoop++ : 0;

  double cy = y;
  for (QBlock *child : items)
  {
    if (isBranch)
    {
      child->place(x + (width - child->width) / 2, cy, nextLoop, loopNumber);
      cy += child->height;
    }
    else
    {
      const double cx = child == items.first() ? x + leftMargin : x + width - rightMargin - child->width;
      child->place(cx, y + topMargin, nextLoop, loopNumber);
    }
  }
}

void QBlock::drawCaption(QPainter *canvas, const QRectF &rect, const double z, const QString &text)
{
  canvas->save();
  canvas->translate(rect.center());
  canvas->scale(z, z);
  canvas->setFont(chartFont());
  const QSizeF size = rect.size() / z;
  canvas->drawText(QRectF(-size.width()/2, -size.height()/2, size.width(), size.height()),
                   Qt::AlignCenter | Qt::TextDontClip, text);
  canvas->restore();
}

namespace {

void drawDown(QPainter *canvas, double x, double y, double end, double z)
{
  canvas->drawLine(QLineF(x, y, x, end));
  QFlowChart::drawBottomArrow(canvas, QPointF(x, end), QSizeF(7 * z, 11 * z));
}

void drawTerminal(QPainter *canvas, double x, double top, double z, const QString &label)
{
  const QRectF oval(x - 60 * z, top, 120 * z, 30 * z);
  canvas->drawRoundedRect(oval, 15 * z, 15 * z);
  QBlock::drawCaption(canvas, oval, z, label);
}

void drawGuard(QPainter *canvas, const QRectF &rect, const QString &text, double z, bool hexagon)
{
  const double inset = hexagon ? 28 * z : rect.width() / 2;
  const double cy = rect.center().y();
  QPolygonF outline;
  outline << QPointF(rect.left(), cy) << QPointF(rect.left() + inset, rect.top());
  if (hexagon) outline << QPointF(rect.right() - inset, rect.top());
  outline << QPointF(rect.right(), cy) << QPointF(rect.right() - inset, rect.bottom());
  if (hexagon) outline << QPointF(rect.left() + inset, rect.bottom());
  canvas->drawPolygon(outline);
  QBlock::drawCaption(canvas, rect, z, text);
}

// Paired on-page connectors avoid drawing a jump through unrelated branches.
// The loop number belongs to the innermost enclosing loop, including after edits.
void drawConnector(QPainter *canvas, double cx, double cy, double z, const QString &label)
{
  const QRectF circle(cx - 17 * z, cy - 17 * z, 34 * z, 34 * z);
  canvas->drawEllipse(circle);
  QBlock::drawCaption(canvas, circle, z, label);
}

void drawJumpTarget(QPainter *canvas, double cx, double cy, double z, bool isBreak, int number)
{
  const int direction = isBreak ? 1 : -1;
  drawConnector(canvas, cx - direction * 62 * z, cy, z, QString(isBreak ? "B%1" : "C%1").arg(number));
  canvas->drawLine(QLineF(cx - direction * 45 * z, cy, cx, cy));
  QFlowChart::drawRightArrow(canvas, QPointF(cx, cy), QSizeF(direction * 11 * z, 7 * z));
}

} // namespace

void QBlock::drawReturnLines(QPainter *canvas, double mergeY) const
{
  // Called on the algorithm after the children have painted their backgrounds.
  // All early returns on one side share a single vertical line.
  const double z = zoom();
  for (auto side : {ReturnLeft, ReturnRight})
  {
    if (!(item(0)->exits & side)) continue;
    const double rail = side == ReturnLeft ? x + 6 * z : x + width - 6 * z;
    double top = mergeY;
    QList<const QBlock *> pending{item(0)};
    while (!pending.isEmpty())
    {
      const QBlock *node = pending.takeLast();
      if (!(node->exits & side)) continue;
      if (!node->items.isEmpty())
      {
        for (auto *child : node->items) pending.append(child);
        continue;
      }
      const double turn = node->y + node->height - 8 * z;
      canvas->drawLine(QLineF(node->x + node->width / 2, turn, rail, turn));
      top = qMin(top, turn);
    }
    canvas->drawLine(QLineF(rail, top, rail, mergeY));
    canvas->drawLine(QLineF(rail, mergeY, x + width / 2, mergeY));
  }
}

void QBlock::paint(QPainter *canvas, bool fontSizeInPoints) const
{
  if (!flowChart()) return;
  const QFlowChartStyle st = flowChart()->chartStyle();
  const bool selected = flowChart()->status() == QFlowChart::Selectable && isActive();
  const double z = zoom();
  const double lw = st.lineWidth() * z;
  const double cx = x + width / 2;
  const double bottom = y + height;
  const double left = x + 6 * z;
  const double right = x + width - 6 * z;
  const double bodyBottom = bottom - bottomMargin;
  const double halfWidth = shapeSize.width() / 2;

  QPen pen(selected ? st.selectedForeground() : st.normalForeground(), lw);
  pen.setCapStyle(Qt::FlatCap);
  pen.setJoinStyle(Qt::MiterJoin);
  canvas->setPen(pen);
  canvas->setBrush(selected ? st.selectedBackground() : st.normalBackground());
  canvas->fillRect(QRectF(x, y, width, height), canvas->brush());

  if (isBranch)
  {
    if (items.isEmpty())
      canvas->drawLine(QLineF(cx, y - 0.5, cx, bottom + 0.5));
  }
  else if (type() == "algorithm" && items.size() == 1)
  {
    drawTerminal(canvas, cx, y + lw, z, tr("BEGIN"));
    canvas->drawLine(QLineF(cx, y + lw + 30 * z, cx, y + topMargin + 0.5));
    const int paths = item(0)->exits;
    const double mergeY = bodyBottom + (paths & SideReturns ? 16 : 0) * z;
    double stem = (paths & Next) ? bodyBottom - 0.5 : mergeY;
    if (paths & ReturnLink)
    {
      const double linkY = mergeY + 22 * z;
      drawConnector(canvas, cx - 62 * z, linkY, z, "R");
      canvas->drawLine(QLineF(cx - 45 * z, linkY, cx, linkY));
      QFlowChart::drawRightArrow(canvas, QPointF(cx, linkY), QSizeF(11 * z, 7 * z));
      if (!(paths & (Next | SideReturns))) stem = linkY;
    }
    drawDown(canvas, cx, stem, bottom - 30 * z - lw, z);
    drawTerminal(canvas, cx, bottom - 30 * z - lw, z, tr("END"));
  }
  else if (type() == "if" && items.size() == 2)
  {
    const QRectF guard(QPointF(cx - halfWidth, y + 16 * z), shapeSize);
    const double cy = guard.center().y();
    drawDown(canvas, cx, y - 0.5, guard.top(), z);
    drawGuard(canvas, guard, caption, z, false);
    for (int i = 0; i < 2; ++i)
    {
      const QBlock *path = item(i);
      const double px = path->x + path->width / 2;
      const double side = i ? guard.right() : guard.left();
      drawCaption(canvas, QRectF(side + (i ? 0 : -36) * z, cy - 22 * z, 36 * z, 20 * z),
                  z, i ? tr("No") : tr("Yes"));
      canvas->drawLine(QLineF(side, cy, px, cy));
      canvas->drawLine(QLineF(px, cy, px, path->y));
      if (path->exits & Next)
      {
        const double merge = bottom - 10 * z;
        canvas->drawLine(QLineF(px, path->y + path->height, px, merge));
        canvas->drawLine(QLineF(px, merge, cx, merge));
      }
    }
    if (exits & Next)
      canvas->drawLine(QLineF(cx, bottom - 10 * z, cx, bottom + 0.5));
  }
  else if (isLoop() && items.size() == 1)
  {
    const int paths = item(0)->exits;
    const bool post = type() == "post";
    const bool counted = type() == "for";
    const double exitY = bottom - (paths & Break ? 22 : 8) * z;
    const double turnY = bodyBottom + (paths & (Break | Continue) ? 24 : 12) * z;
    const double guardTop = post ? bodyBottom + (paths & Continue ? 48 : 16) * z : y + 32 * z;
    const QRectF guard(QPointF(cx - halfWidth, guardTop), shapeSize);
    const double cy = guard.center().y();

    if (post)
      canvas->drawLine(QLineF(cx, y - 0.5, cx, y + topMargin));
    if (!post || (paths & (Next | Continue)))
    {
      drawDown(canvas, cx, post ? (paths & Next ? bodyBottom : turnY) : y - 0.5, guardTop, z);
      drawGuard(canvas, guard, caption, z, counted);
      if (!counted)
      {
        drawCaption(canvas, QRectF(post ? guard.left() - 36 * z : guard.right(),
                                  cy - 22 * z, 36 * z, 20 * z),
                    z, post ? tr("Yes") : tr("No"));
        drawCaption(canvas, QRectF(cx + z, guard.bottom() + z, 36 * z, 20 * z),
                    z, post ? tr("No") : tr("Yes"));
      }

      if (post)
      {
        canvas->drawLine(QLineF(guard.left(), cy, left, cy));
        canvas->drawLine(QLineF(cx, guard.bottom(), cx, bottom + 0.5));
      }
      else
      {
        canvas->drawLine(QLineF(cx, guard.bottom(), cx, y + topMargin));
        canvas->drawLine(QLineF(guard.right(), cy, right, cy));
        canvas->drawLine(QLineF(right, cy, right, exitY));
        canvas->drawLine(QLineF(right, exitY, cx, exitY));
        canvas->drawLine(QLineF(cx, exitY, cx, bottom + 0.5));
        if (paths & Next)
          canvas->drawLine(QLineF(cx, bodyBottom, cx, turnY));
        if (paths & (Next | Continue))
          canvas->drawLine(QLineF(cx, turnY, left, turnY));
      }

      if (paths & (Next | Continue))
      {
        const double backY = counted ? cy : y + 8 * z;
        const double backX = counted ? guard.left() : cx;
        canvas->drawLine(QLineF(left, post ? cy : turnY, left, backY));
        canvas->drawLine(QLineF(left, backY, backX, backY));
        QFlowChart::drawRightArrow(canvas, QPointF(backX, backY), QSizeF(11 * z, 7 * z));
      }
    }
    else if (paths & Break)
      canvas->drawLine(QLineF(cx, exitY, cx, bottom + 0.5));

    if (paths & Continue) drawJumpTarget(canvas, cx, turnY, z, false, loopNumber);
    if (paths & Break) drawJumpTarget(canvas, cx, exitY, z, true, loopNumber);
  }
  else
  {
    const QRectF rect(QPointF(cx - halfWidth, y + topMargin), shapeSize);
    drawDown(canvas, cx, y - 0.5, rect.top(), z);
    if (type() == "io" || type() == "ou")
    {
      const QPointF slant(15 * z, 0);
      QPolygonF outline;
      outline << rect.topLeft() + 2 * slant << rect.topRight()
              << rect.bottomRight() - 2 * slant << rect.bottomLeft();
      canvas->drawPolygon(outline);
    }
    else
      canvas->drawRect(rect);
    drawCaption(canvas, rect, z, caption);
    if (exits & Next)
      canvas->drawLine(QLineF(cx, rect.bottom(), cx, bottom + 0.5));
    else if (exits & SideReturns)
      canvas->drawLine(QLineF(cx, rect.bottom(), cx, bottom - 8 * z));
    else if (exits == ReturnLink || loopNumber)
    {
      drawDown(canvas, cx, rect.bottom(), bottom - 41 * z, z);
      const QString label = exits == ReturnLink ? QString("R")
                            : QString(exits == Break ? "B%1" : "C%1").arg(loopNumber);
      drawConnector(canvas, cx, bottom - 24 * z, z, label);
    }
  }

  for (const QBlock *child : items)
    child->paint(canvas, fontSizeInPoints);

  if (type() == "algorithm" && items.size() == 1 && (item(0)->exits & SideReturns))
  {
    canvas->setPen(pen);
    drawReturnLines(canvas, bodyBottom + 16 * z);
  }
}

double QBlock::zoom() const
{
  if (flowChart())
  {
    return flowChart()->zoom();
  }
  else
  {
    return 1;
  }
}

QBlock * QBlock::blockAt(int px, int py)
{
  QRectF rect(x, y, width, height);
  if (!rect.contains(px, py)) return 0;
  else
  {
    for (int i = 0; i < items.size(); ++i)
    {
      QBlock *tmp = item(i)->blockAt(px, py);
      if (tmp) return tmp;
    }
    return this;
  }
}

QDomElement QBlock::xmlNode(QDomDocument & doc) const
{
  QDomElement self = doc.createElement(type());
  QList<QString> sl = attributes.keys();
  for (int i = 0; i < sl.size(); ++i)
  {
    if (sl.at(i) != "type")
    {
      self.setAttribute(sl.at(i), attributes.value(sl.at(i), QString()));
    }
  }


  for (int i = 0; i < items.size(); ++i)
  {
    QDomElement child = item(i)->xmlNode(doc);
    self.appendChild(child);
  }
  return self;
}

void QBlock::setXmlNode(const QDomElement & node)
{
  clear();
  setType(node.nodeName());
  QDomNamedNodeMap attrs = node.attributes();
  for (int i = 0; i < attrs.size(); ++i)
  {
    QDomAttr da = attrs.item(i).toAttr();
    if(da.name() != "type")
    {
      attributes.insert(da.name(), da.value());
    }
  }
  if (type() == "branch") isBranch = true;
  else isBranch = false;
  QDomNodeList children = node.childNodes();
  for(int i = 0; i < children.size(); ++i)
  {
    if (children.at(i).isElement())
    {
      QDomElement child = children.at(i).toElement();
      QBlock *block = new QBlock();
      block->setFlowChart(flowChart());
      block->setXmlNode(child);
      append(block);
    }
  }
}

void QBlock::insertXmlTree(int aIndex, const QDomElement & algorithm)
{
  if (isBranch)
  {
    QDomElement branch = algorithm.firstChildElement("branch");
    if(!branch.isNull())
    {
      QDomNodeList children = branch.childNodes();
      int ind = aIndex;
      for(int i = 0; i < children.size(); ++i)
      {
        if (children.at(i).isElement())
        {
          QDomElement child = children.at(i).toElement();
          QBlock *block = new QBlock();
          block->setFlowChart(flowChart());
          block->setXmlNode(child);
          insert(ind, block);
          ind++;
        }
      }
    }
  }
}

bool QBlock::isActive() const
{
  if(flowChart())
  {
    if (flowChart()->activeBlock() == this) return true;
    else if (parent)
    {
      return parent->isActive();
    }
    else
    {
      return false;
    }

  }
  else
    return false;
}
