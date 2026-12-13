#pragma once

#include <QQuickItem>

namespace KytMusic {

// Erases only the 4 outer corner spandrels of the window backbuffer via Destination-Out blending.
class WindowCornerMask : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)

public:
    explicit WindowCornerMask(QQuickItem *parent = nullptr);

    qreal radius() const { return m_radius; }
    void setRadius(qreal r);

    static void registerQmlType();

Q_SIGNALS:
    void radiusChanged();

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;

private:
    qreal m_radius = 8.0;
};

} // namespace KytMusic
