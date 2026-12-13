#include "WindowCornerMask.h"

#include <QQmlEngine>
#include <QQuickWindow>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGRendererInterface>
#include <algorithm>
#include <cstring>

namespace KytMusic {
namespace {

class CornerCutoutShader final : public QSGMaterialShader
{
public:
    CornerCutoutShader()
    {
        setFlag(QSGMaterialShader::UpdatesGraphicsPipelineState, true);
        setShaderFileName(VertexStage, QStringLiteral(":/qt/qml/org/kde/kytmusic/shaders/cornercutout.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/qt/qml/org/kde/kytmusic/shaders/cornercutout.frag.qsb"));
    }

    bool updateUniformData(RenderState &state, QSGMaterial *newMaterial, QSGMaterial *oldMaterial) override;
    bool updateGraphicsPipelineState(RenderState &state, GraphicsPipelineState *ps,
                                     QSGMaterial *newMaterial, QSGMaterial *oldMaterial) override;
};

class CornerCutoutMaterial final : public QSGMaterial
{
public:
    CornerCutoutMaterial()
    {
        setFlag(QSGMaterial::Blending, true);
    }

    QSGMaterialType *type() const override
    {
        static QSGMaterialType typeId;
        return &typeId;
    }

    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override
    {
        return new CornerCutoutShader();
    }

    int compare(const QSGMaterial *other) const override
    {
        const auto *o = static_cast<const CornerCutoutMaterial *>(other);
        if (qFuzzyCompare(m_radius, o->m_radius)) {
            return 0;
        }
        return m_radius < o->m_radius ? -1 : 1;
    }

    float radius() const { return m_radius; }
    void setRadius(float r) { m_radius = r; }

private:
    float m_radius = 8.0f;
};

bool CornerCutoutShader::updateUniformData(RenderState &state, QSGMaterial *newMaterial, QSGMaterial *oldMaterial)
{
    bool changed = false;
    QByteArray *buf = state.uniformData();
    if (!buf || buf->size() < 72) {
        return false;
    }

    if (state.isMatrixDirty()) {
        std::memcpy(buf->data(), state.combinedMatrix().constData(), 64);
        changed = true;
    }
    if (state.isOpacityDirty()) {
        const float opacity = state.opacity();
        std::memcpy(buf->data() + 64, &opacity, sizeof(float));
        changed = true;
    }

    const auto *newMat = static_cast<const CornerCutoutMaterial *>(newMaterial);
    const auto *oldMat = static_cast<const CornerCutoutMaterial *>(oldMaterial);
    if (!oldMat || !qFuzzyCompare(newMat->radius(), oldMat->radius())) {
        const float r = newMat->radius();
        std::memcpy(buf->data() + 68, &r, sizeof(float));
        changed = true;
    }
    return changed;
}

bool CornerCutoutShader::updateGraphicsPipelineState(RenderState &state, GraphicsPipelineState *ps,
                                                     QSGMaterial *newMaterial, QSGMaterial *oldMaterial)
{
    Q_UNUSED(state);
    Q_UNUSED(newMaterial);
    Q_UNUSED(oldMaterial);
    ps->blendEnable = true;
    ps->cullMode = GraphicsPipelineState::CullNone;
    ps->separateBlendFactors = true;
    ps->srcColor = GraphicsPipelineState::Zero;
    ps->dstColor = GraphicsPipelineState::OneMinusSrcAlpha;
    ps->srcAlpha = GraphicsPipelineState::Zero;
    ps->dstAlpha = GraphicsPipelineState::OneMinusSrcAlpha;
    ps->opColor = GraphicsPipelineState::BlendOp::Add;
    ps->opAlpha = GraphicsPipelineState::BlendOp::Add;
    return true;
}

void writeCornerQuad(QSGGeometry::TexturedPoint2D *&dst,
                     float x0, float y0, float x1, float y1,
                     float u0, float v0, float u1, float v1)
{
    // Triangle 1: TL, TR, BL
    dst[0].set(x0, y0, u0, v0);
    dst[1].set(x1, y0, u1, v0);
    dst[2].set(x0, y1, u0, v1);
    // Triangle 2: TR, BR, BL
    dst[3].set(x1, y0, u1, v0);
    dst[4].set(x1, y1, u1, v1);
    dst[5].set(x0, y1, u0, v1);
    dst += 6;
}

} // namespace

WindowCornerMask::WindowCornerMask(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::NoButton);
    setEnabled(false);
}

void WindowCornerMask::registerQmlType()
{
    static bool registered = false;
    if (!registered) {
        qmlRegisterType<WindowCornerMask>("org.kde.kytmusic", 1, 0, "WindowCornerMask");
        registered = true;
    }
}

void WindowCornerMask::setRadius(qreal r)
{
    const qreal clamped = std::max<qreal>(0.0, r);
    if (qFuzzyCompare(m_radius, clamped)) {
        return;
    }
    m_radius = clamped;
    Q_EMIT radiusChanged();
    update();
}

void WindowCornerMask::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        update();
    }
}

QSGNode *WindowCornerMask::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    const qreal w = width();
    const qreal h = height();
    if (m_radius <= 0.0 || w <= 0.0 || h <= 0.0
        || !window() || !window()->rendererInterface()
        || window()->rendererInterface()->graphicsApi() == QSGRendererInterface::Software) {
        delete oldNode;
        return nullptr;
    }

    auto *node = static_cast<QSGGeometryNode *>(oldNode);
    if (!node) {
        node = new QSGGeometryNode();
        auto *geom = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 24);
        geom->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(geom);
        node->setFlag(QSGNode::OwnsGeometry);

        auto *mat = new CornerCutoutMaterial();
        node->setMaterial(mat);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    const float r = static_cast<float>(std::min({ m_radius, w * 0.5, h * 0.5 }));
    const float fw = static_cast<float>(w);
    const float fh = static_cast<float>(h);

    auto *mat = static_cast<CornerCutoutMaterial *>(node->material());
    if (!qFuzzyCompare(mat->radius(), r)) {
        mat->setRadius(r);
        node->markDirty(QSGNode::DirtyMaterial);
    }

    QSGGeometry *geom = node->geometry();
    auto *verts = geom->vertexDataAsTexturedPoint2D();

    // Four r x r corner quads; UVs encode offset from each corner's inner arc center.
    writeCornerQuad(verts, 0.0f,   0.0f,   r,  r,  r,    r,    0.0f, 0.0f); // Top-Left
    writeCornerQuad(verts, fw - r, 0.0f,   fw, r,  0.0f, r,    r,    0.0f); // Top-Right
    writeCornerQuad(verts, 0.0f,   fh - r, r,  fh, r,    0.0f, 0.0f, r);    // Bottom-Left
    writeCornerQuad(verts, fw - r, fh - r, fw, fh, 0.0f, 0.0f, r,    r);    // Bottom-Right
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}

} // namespace KytMusic
