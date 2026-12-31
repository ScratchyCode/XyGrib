#include "MapGLCanvas.h"

#include <QOpenGLContext>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QMatrix4x4>
#include <QElapsedTimer>

//-------------------------------------------------------------------------------
// Composite shader: one textured quad per layer. The fragment stage just
// fetches the layer texel; blending (premultiplied) stacks overlay over
// base. The pan shift is added to the UVs so a pan re-samples the cached
// textures on the GPU instead of re-rasterizing the scene.
//-------------------------------------------------------------------------------
static const char *kVertSrc =
    "#version 330 core\n"
    "layout(location=0) in vec2 aPos;\n"
    "out vec2 vUv;\n"
    "// The layer texture is the widget plus a margin on every side: map the\n"
    "// widget's 0..1 uv onto the layer sub-rect [margin+shift, margin+shift+w].\n"
    "uniform vec2 uUvScale;\n"
    "uniform vec2 uUvBias;\n"
    "void main() {\n"
    "    vec2 uv = vec2((aPos.x + 1.0) * 0.5, (1.0 - aPos.y) * 0.5);\n"
    "    vUv = uv * uUvScale + uUvBias;\n"
    "    gl_Position = vec4(aPos, 0.0, 1.0);\n"
    "}\n";

static const char *kFragSrc =
    "#version 330 core\n"
    "in vec2 vUv;\n"
    "uniform sampler2D uTex;\n"
    "out vec4 oColor;\n"
    "void main() {\n"
    "    oColor = texture(uTex, vUv);\n"
    "}\n";

static const float kQuad[8] = { -1,-1,  1,-1,  -1,1,  1,1 };

// Quad corners for one instanced line segment: (t, side).
static const float kLineCorners[8] = { 0,-1,  1,-1,  0,1,  1,1 };

//-------------------------------------------------------------------------------
// Lines as geometry: each segment becomes two triangles expanded around the
// segment axis in screen space, so width and antialiasing are done in the
// shader (the painter path needed AA strokes per segment). Premultiplied
// output matches the composite blend function.
//
// Endpoints arrive in projection units and are placed by the view uniforms
// (see Projection::projUnits): pan and zoom only change uniforms, so the
// geometry is uploaded once and never re-projected.
//-------------------------------------------------------------------------------
static const char *kLineVertSrc =
    "#version 330 core\n"
    "layout(location=0) in vec2 aCorner;\n"   // x = t (0..1), y = side (-1/+1)
    "layout(location=1) in vec2 aP0;\n"       // projection units
    "layout(location=2) in vec2 aP1;\n"       // projection units
    "layout(location=3) in vec4 aColor;\n"
    "layout(location=4) in float aWidth;\n"   // full stroke width, px
    "uniform vec2 uViewport;\n"
    "uniform vec2 uCenter;\n"
    "uniform vec2 uScale;\n"
    "uniform float uPixelRatio;\n"           // device pixels per logical pixel
    "out float vDist;\n"
    "out float vHalf;\n"
    "out vec4 vColor;\n"
    "void main() {\n"
    "    vec2 s0 = vec2(uViewport.x * 0.5 + uScale.x * (aP0.x - uCenter.x),\n"
    "                   uViewport.y * 0.5 - uScale.y * (aP0.y - uCenter.y));\n"
    "    vec2 s1 = vec2(uViewport.x * 0.5 + uScale.x * (aP1.x - uCenter.x),\n"
    "                   uViewport.y * 0.5 - uScale.y * (aP1.y - uCenter.y));\n"
    "    vec2 dir = s1 - s0;\n"
    "    float len = length(dir);\n"
    "    dir = (len > 0.0) ? dir / len : vec2(1.0, 0.0);\n"
    "    vec2 perp = vec2(-dir.y, dir.x);\n"
    "    float hw = aWidth * 0.5;\n"
    // One device pixel of room for the antialiasing ramp: without it a
    // sub-pixel line falls between the pixel centres and breaks up.
    "    float ext = hw + 1.0 / uPixelRatio;\n"
    "    vec2 pos = mix(s0, s1, aCorner.x)\n"
    "             + perp * (aCorner.y * ext);\n"
    "    vec2 ndc = vec2(pos.x / uViewport.x * 2.0 - 1.0,\n"
    "                    1.0 - pos.y / uViewport.y * 2.0);\n"
    "    vDist = aCorner.y * ext * uPixelRatio;\n"
    "    vHalf = hw * uPixelRatio;\n"
    "    vColor = aColor;\n"
    "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
    "}\n";

static const char *kLineFragSrc =
    "#version 330 core\n"
    "in float vDist;\n"
    "in float vHalf;\n"
    "in vec4 vColor;\n"
    "out vec4 oColor;\n"
    "void main() {\n"
    "    float d = abs(vDist);\n"
    "    float a = clamp(vHalf + 0.5 - d, 0.0, 1.0) * vColor.a;\n"
    "    oColor = vec4(vColor.rgb * a, a);\n"
    "}\n";

//-------------------------------------------------------------------------------
// Scalar-field colormap: per display pixel, read the lon/lat from the mapping
// texture, interpolate the grid values, look the colour up in the LUT.
// Undefined cells (NaN) stay transparent so the base map shows through.
//
// The interpolation is GriddedRecord::getInterpolatedValueUsingRegularGrid(),
// step by step, so that both renderers show the same field: hermite weights,
// and the three corners that are left where one is undefined (coasts).
//-------------------------------------------------------------------------------
static const char *kFieldVertSrc =
    "#version 330 core\n"
    "layout(location=0) in vec2 aPos;\n"
    "out vec2 vUv;\n"
    "uniform vec2 uUvScale;\n"
    "uniform vec2 uUvBias;\n"
    "void main() {\n"
    "    vec2 uv = vec2((aPos.x + 1.0) * 0.5, (1.0 - aPos.y) * 0.5);\n"
    "    vUv = uv * uUvScale + uUvBias;\n"
    "    gl_Position = vec4(aPos, 0.0, 1.0);\n"
    "}\n";

static const char *kFieldFragSrc =
    "#version 330 core\n"
    "in vec2 vUv;\n"
    "uniform sampler2D uGrid;\n"
    "uniform sampler2D uMap;\n"
    "uniform sampler2D uMapX;\n"
    "uniform sampler2D uMapY;\n"
    "uniform sampler2D uLut;\n"
    "uniform int uSeparable;\n"
    "uniform vec2 uGridSize;\n"
    "uniform vec4 uGeo;\n"
    "uniform vec2 uVRange;\n"
    "out vec4 oColor;\n"
    "uniform int uInterpolate;\n"
    "const float kUndef = 1e30;\n"
    "float cell(ivec2 c) {\n"
    "    ivec2 n = textureSize(uGrid, 0);\n"
    "    int turn = int(round(abs(360.0 / uGeo.z)));\n"
    "    if (c.x >= n.x && turn <= n.x) c.x -= turn;\n"   // around the world
    "    if (c.x < 0 || c.y < 0 || c.x >= n.x || c.y >= n.y) return kUndef;\n"
    "    float v = texelFetch(uGrid, c, 0).r;\n"
    "    return isnan(v) ? kUndef : v;\n"
    "}\n"
    // Triangle with the right angle at a, legs towards b and c.
    "float corner3(float a, float b, float c, float kx, float ky) {\n"
    "    float k = kx + ky;\n"
    "    if (k > 1.0) return kUndef;\n"
    "    if (k <= 0.0) return a;\n"
    "    return mix(mix(a, c, k), mix(a, b, k), kx / k);\n"
    "}\n"
    "float fieldValue(vec2 g) {\n"
    "    ivec2 i0 = ivec2(floor(g));\n"
    "    vec2 d = g - vec2(i0);\n"
    // A point on a grid line does not need the cells beyond it.
    "    ivec2 st = ivec2(d.x > 1e-4 ? 1 : 0, d.y > 1e-4 ? 1 : 0);\n"
    "    float v00 = cell(i0);\n"
    "    float v10 = cell(i0 + ivec2(st.x, 0));\n"
    "    float v01 = cell(i0 + ivec2(0, st.y));\n"
    "    float v11 = cell(i0 + st);\n"
    "    bvec4 bad = greaterThanEqual(vec4(v00, v10, v01, v11), vec4(kUndef));\n"
    "    int nbad = int(bad.x) + int(bad.y) + int(bad.z) + int(bad.w);\n"
    "    if (nbad > 1) return kUndef;\n"
    "    if (uInterpolate == 0)\n"
    "        return d.x < 0.5 ? (d.y < 0.5 ? v00 : v01)\n"
    "                         : (d.y < 0.5 ? v10 : v11);\n"
    "    d = d * d * (3.0 - 2.0 * d);\n"
    "    if (nbad == 0)\n"
    "        return mix(mix(v00, v10, d.x), mix(v01, v11, d.x), d.y);\n"
    "    if (bad.x) return corner3(v11, v01, v10, 1.0 - d.x, 1.0 - d.y);\n"
    "    if (bad.z) return corner3(v10, v11, v00, d.y, 1.0 - d.x);\n"
    "    if (bad.y) return corner3(v01, v00, v11, 1.0 - d.y, d.x);\n"
    "    return corner3(v00, v10, v01, d.x, d.y);\n"
    "}\n"
    "void main() {\n"
    "    vec2 ll = (uSeparable != 0)\n"
    "            ? vec2(texture(uMapX, vec2(vUv.x, 0.5)).x,\n"
    "                   texture(uMapY, vec2(vUv.y, 0.5)).x)\n"
    "            : texture(uMap, vUv).xy;\n"
    "    float gi = (ll.x - uGeo.x) / uGeo.z;\n"
    "    float gj = (ll.y - uGeo.y) / uGeo.w;\n"
    // The grid may start at 0 (global files) while the view is centred on
    // negative longitudes, or the other way round: go around the world.
    "    float turn = abs(360.0 / uGeo.z);\n"
    "    gi -= turn * floor(gi / turn);\n"
    "    oColor = vec4(0.0);\n"
    "    if (gi > max(uGridSize.x - 1.0, turn * step(turn, uGridSize.x + 0.05))\n"
    "        || gj < 0.0 || gj > uGridSize.y - 1.0)\n"
    "        return;\n"
    "    float v = fieldValue(vec2(gi, gj));\n"
    "    if (v >= kUndef)\n"
    "        return;\n"
    "    float t = clamp((v - uVRange.x) / (uVRange.y - uVRange.x), 0.0, 1.0);\n"
    "    float n = float(textureSize(uLut, 0).x);\n"
    "    oColor = texture(uLut, vec2((t * (n - 1.0) + 0.5) / n, 0.5));\n"
    "}\n";

//-------------------------------------------------------------------------------
// Map labels: one textured quad per label, anchored in projection units and
// offset/sized in screen pixels (text size is screen-fixed), sampling the
// white-on-transparent label atlas and tinting it with the instance colour.
//-------------------------------------------------------------------------------
static const char *kLabelVertSrc =
    "#version 330 core\n"
    "layout(location=0) in vec2 aCorner;\n"   // (0..1, 0..1)
    "layout(location=1) in vec4 aPos;\n"      // u, v, dx, dy
    "layout(location=2) in vec4 aRect;\n"     // w, h, u0, v0
    "layout(location=3) in vec4 aUv1;\n"      // u1, v1, -, -
    "layout(location=4) in vec4 aColor;\n"
    "uniform vec2 uViewport;\n"
    "uniform vec2 uCenter;\n"
    "uniform vec2 uScale;\n"
    "out vec2 vUv;\n"
    "out vec4 vColor;\n"
    "void main() {\n"
    "    vec2 anchor = vec2(uViewport.x * 0.5 + uScale.x * (aPos.x - uCenter.x),\n"
    "                       uViewport.y * 0.5 - uScale.y * (aPos.y - uCenter.y));\n"
    "    vec2 pos = anchor + vec2(aPos.z + aCorner.x * aRect.x,\n"
    "                             aPos.w + aCorner.y * aRect.y);\n"
    "    vec2 ndc = vec2(pos.x / uViewport.x * 2.0 - 1.0,\n"
    "                    1.0 - pos.y / uViewport.y * 2.0);\n"
    "    vUv = mix(aRect.zw, aUv1.xy, aCorner);\n"
    "    vColor = aColor;\n"
    "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
    "}\n";

static const char *kLabelFragSrc =
    "#version 330 core\n"
    "in vec2 vUv;\n"
    "in vec4 vColor;\n"
    "uniform sampler2D uAtlas;\n"
    "out vec4 oColor;\n"
    "void main() {\n"
    "    float a = texture(uAtlas, vUv).a * vColor.a;\n"
    "    oColor = vec4(vColor.rgb * a, a);\n"
    "}\n";

//-------------------------------------------------------------------------------
// Coast fill: flat-coloured triangles (land / lake levels), no texture.
//-------------------------------------------------------------------------------
static const char *kCoastVertSrc =
    "#version 330 core\n"
    "layout(location=0) in vec2 aPos;\n"     // projection units
    "layout(location=1) in vec4 aColor;\n"
    "uniform vec2 uViewport;\n"
    "uniform vec2 uCenter;\n"
    "uniform vec2 uScale;\n"
    "out vec4 vColor;\n"
    "void main() {\n"
    "    vec2 pos = vec2(uViewport.x * 0.5 + uScale.x * (aPos.x - uCenter.x),\n"
    "                    uViewport.y * 0.5 - uScale.y * (aPos.y - uCenter.y));\n"
    "    vec2 ndc = vec2(pos.x / uViewport.x * 2.0 - 1.0,\n"
    "                    1.0 - pos.y / uViewport.y * 2.0);\n"
    "    vColor = aColor;\n"
    "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
    "}\n";

static const char *kCoastFragSrc =
    "#version 330 core\n"
    "in vec4 vColor;\n"
    "out vec4 oColor;\n"
    "void main() {\n"
    "    oColor = vColor;\n"
    "}\n";

QSurfaceFormat mapGLCanvasFormat ()
{
    QSurfaceFormat fmt;
    fmt.setRenderableType (QSurfaceFormat::OpenGL);
    fmt.setVersion (3, 3);
    fmt.setProfile (QSurfaceFormat::CoreProfile);
    // Qt's own default. The canvas does not need them, but the window format
    // that the application default is derived from does (QPainter-on-GL
    // clipping), and using one format everywhere keeps every context in the
    // same share group.
    fmt.setDepthBufferSize (24);
    fmt.setStencilBufferSize (8);
    return fmt;
}

//-------------------------------------------------------------------------------
bool mapGLContextAvailable ()
{
    // Cached: the answer cannot change within a process, and both main() and
    // the Terrain constructor ask for it at startup.
    static const bool available = [] () {
        QOpenGLContext probe;
        probe.setFormat (mapGLCanvasFormat ());
        if (! probe.create ()) {
            qWarning () << "MapGLCanvas: no OpenGL 3.3 context available";
            return false;
        }
        const QSurfaceFormat got = probe.format ();
        const bool v33 = got.majorVersion () > 3
                || (got.majorVersion () == 3 && got.minorVersion () >= 3);
        if (! v33) {
            qWarning () << "MapGLCanvas: OpenGL 3.3 required, got"
                        << got.majorVersion () << "." << got.minorVersion ();
        }
        return v33;
    } ();
    return available;
}

//===============================================================================
MapGLCanvas::MapGLCanvas (QWidget *parent)
    : QOpenGLWidget (parent)
{
    // Must be set before the widget is shown: this decides the context the
    // platform hands us (see mapGLCanvasFormat()).
    setFormat (mapGLCanvasFormat ());

    // All interaction belongs to the parent (Terrain); POI children stack
    // above this canvas and must keep receiving their events.
    setAttribute (Qt::WA_TransparentForMouseEvents, true);
    setAutoFillBackground (false);
}

//-------------------------------------------------------------------------------
void MapGLCanvas::initializeGL ()
{
    initializeOpenGLFunctions ();

    // A re-created context (widget reparented, driver reset) loses every
    // texture: force a full reallocation on the next upload.
    m_layerW = m_layerH = 0;
    m_mapTexW = m_mapTexH = 0;
    m_baseSize = m_meteoSize = m_foreSize = QSize ();
    m_atlasSize = QSize ();

    // A core profile context refuses vertex attribute state with no VAO
    // bound (GL_INVALID_OPERATION, and nothing draws). One VAO for the
    // whole canvas is enough: every draw re-specifies its pointers.
    if (m_vao.isCreated ())
        m_vao.destroy ();          // context was recreated: old name is dead
    if (!m_vao.create ()) {
        qWarning () << "MapGLCanvas: VAO creation failed";
        m_glBroken = true;
        return;
    }
    m_vao.bind ();

    m_progOwn = createShaderProgram (kVertSrc, kFragSrc);
    if (m_progOwn == nullptr) {
        m_glBroken = true;
        return;
    }
    qInfo () << "MapGLCanvas: GL init ok, prog" << m_progOwn->programId ()
             << "version" << (const char*) glGetString (GL_VERSION)
             << "renderer" << (const char*) glGetString (GL_RENDERER);

    glGenTextures (1, &m_texBase);
    glGenTextures (1, &m_texMeteo);
    glGenTextures (1, &m_texFore);
    for (unsigned int *t : { &m_texBase, &m_texMeteo, &m_texFore }) {
        glBindTexture (GL_TEXTURE_2D, *t);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    // Fullscreen quad (triangle strip), owned by the canvas.
    m_vbo.create ();
    m_vbo.bind ();
    m_vbo.setUsagePattern (QOpenGLBuffer::StaticDraw);
    m_vbo.allocate (kQuad, sizeof kQuad);

    // Coast fill.
    m_coastProg = createShaderProgram (kCoastVertSrc, kCoastFragSrc);
    if (m_coastProg == nullptr)
        qWarning () << "MapGLCanvas: coast shader link failed";
    else {
        m_coastVbo.create ();
        m_coastVbo.bind ();
        m_coastVbo.setUsagePattern (QOpenGLBuffer::DynamicDraw);
        m_coastIndices.create ();
        m_coastIndices.setUsagePattern (QOpenGLBuffer::DynamicDraw);
        m_strokeVbo.create ();
        m_strokeVbo.bind ();
        m_strokeVbo.setUsagePattern (QOpenGLBuffer::DynamicDraw);
        m_gridVbo.create ();
        m_gridVbo.bind ();
        m_gridVbo.setUsagePattern (QOpenGLBuffer::DynamicDraw);
        m_metVbo.create ();
        m_metVbo.bind ();
        m_metVbo.setUsagePattern (QOpenGLBuffer::DynamicDraw);
        m_metFillVbo.create ();
        m_metFillVbo.bind ();
        m_metFillVbo.setUsagePattern (QOpenGLBuffer::DynamicDraw);
    }

    // Scalar-field colormap.
    m_fieldProg = createShaderProgram (kFieldVertSrc, kFieldFragSrc);
    if (m_fieldProg == nullptr)
        qWarning () << "MapGLCanvas: field shader link failed";
    else {
        glGenTextures (1, &m_texGrid);
        glGenTextures (1, &m_texMap);
        glGenTextures (1, &m_texMapX);
        glGenTextures (1, &m_texMapY);
        glGenTextures (1, &m_texLut);
        for (unsigned int *t : { &m_texGrid, &m_texMap, &m_texMapX,
                                 &m_texMapY, &m_texLut }) {
            glBindTexture (GL_TEXTURE_2D, *t);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        m_fieldVbo.create ();
        m_fieldVbo.bind ();
        m_fieldVbo.setUsagePattern (QOpenGLBuffer::StaticDraw);
        m_fieldVbo.allocate (kQuad, sizeof kQuad);
    }

    // Map labels.
    m_labelProg = createShaderProgram (kLabelVertSrc, kLabelFragSrc);
    if (m_labelProg == nullptr)
        qWarning () << "MapGLCanvas: label shader link failed";
    else {
        glGenTextures (1, &m_texAtlas);
        glBindTexture (GL_TEXTURE_2D, m_texAtlas);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_labelCornerVbo.create ();
        m_labelCornerVbo.bind ();
        m_labelCornerVbo.setUsagePattern (QOpenGLBuffer::StaticDraw);
        const float corners[8] = { 0, 0,  1, 0,  0, 1,  1, 1 };
        m_labelCornerVbo.allocate (corners, sizeof corners);
        m_labelVbo.create ();
        m_labelVbo.bind ();
        m_labelVbo.setUsagePattern (QOpenGLBuffer::DynamicDraw);
    }

    // Isolines / map strokes as instanced geometry.
    m_lineProg = createShaderProgram (kLineVertSrc, kLineFragSrc);
    if (m_lineProg == 0)
        qWarning () << "MapGLCanvas: isoline shader link failed";
    else {
        m_lineCornerVbo.create ();
        m_lineCornerVbo.bind ();
        m_lineCornerVbo.setUsagePattern (QOpenGLBuffer::StaticDraw);
        m_lineCornerVbo.allocate (kLineCorners, sizeof kLineCorners);
        m_lineVbo.create ();
        m_lineVbo.bind ();
        m_lineVbo.setUsagePattern (QOpenGLBuffer::DynamicDraw);
    }

    // The first Terrain paint can run before this context exists (setScene
    // then has nowhere to upload to). Let the owner re-render now that we
    // can accept a scene.
    cacheUniforms ();
    if (onReady)
        onReady ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::cacheUniforms ()
{
    if (m_progOwn != nullptr) {
        m_u.tex     = m_progOwn->uniformLocation ("uTex");
        m_u.uvScale = m_progOwn->uniformLocation ("uUvScale");
        m_u.uvBias  = m_progOwn->uniformLocation ("uUvBias");
    }
    if (m_coastProg != nullptr) {
        m_u.coastViewport = m_coastProg->uniformLocation ("uViewport");
        m_u.coastCentre   = m_coastProg->uniformLocation ("uCenter");
        m_u.coastScale    = m_coastProg->uniformLocation ("uScale");
    }
    if (m_lineProg != nullptr) {
        m_u.lineViewport  = m_lineProg->uniformLocation ("uViewport");
        m_u.lineCentre    = m_lineProg->uniformLocation ("uCenter");
        m_u.lineScale     = m_lineProg->uniformLocation ("uScale");
        m_u.linePixelRatio = m_lineProg->uniformLocation ("uPixelRatio");
    }
    if (m_labelProg != nullptr) {
        m_u.labelViewport = m_labelProg->uniformLocation ("uViewport");
        m_u.labelCentre   = m_labelProg->uniformLocation ("uCenter");
        m_u.labelScale    = m_labelProg->uniformLocation ("uScale");
        m_u.labelAtlas    = m_labelProg->uniformLocation ("uAtlas");
    }
    if (m_fieldProg != nullptr) {
        m_u.fieldUvScale  = m_fieldProg->uniformLocation ("uUvScale");
        m_u.fieldUvBias   = m_fieldProg->uniformLocation ("uUvBias");
        m_u.fieldGridSize = m_fieldProg->uniformLocation ("uGridSize");
        m_u.fieldGeo      = m_fieldProg->uniformLocation ("uGeo");
        m_u.fieldVRange   = m_fieldProg->uniformLocation ("uVRange");
        m_u.fieldGrid     = m_fieldProg->uniformLocation ("uGrid");
        m_u.fieldMap      = m_fieldProg->uniformLocation ("uMap");
        m_u.fieldMapX     = m_fieldProg->uniformLocation ("uMapX");
        m_u.fieldMapY     = m_fieldProg->uniformLocation ("uMapY");
        m_u.fieldSeparable = m_fieldProg->uniformLocation ("uSeparable");
        m_u.fieldLut      = m_fieldProg->uniformLocation ("uLut");
        m_u.fieldInterpolate = m_fieldProg->uniformLocation ("uInterpolate");
    }
}

//-------------------------------------------------------------------------------
QOpenGLShaderProgram *MapGLCanvas::createShaderProgram (const char *vert, const char *frag)
{
    QOpenGLShaderProgram *prog = new QOpenGLShaderProgram (this);
    if (!prog->addShaderFromSourceCode (QOpenGLShader::Vertex, vert)
        || !prog->addShaderFromSourceCode (QOpenGLShader::Fragment, frag)
        || !prog->link ()) {
        qWarning () << "MapGLCanvas: shader link failed:" << prog->log ();
        delete prog;
        return nullptr;
    }
    return prog;
}

//-------------------------------------------------------------------------------
void MapGLCanvas::uploadLayer (unsigned int tex, QSize& allocated,
                               const QImage& img)
{
    if (img.isNull ())
        return;
    // Premultiplied on input (the renderers allocate it that way); the
    // conversion is a no-op returning the same image if it already is.
    const QImage prem = img.convertToFormat (QImage::Format_ARGB32_Premultiplied);
    glBindTexture (GL_TEXTURE_2D, tex);
    glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
    // The storage is tracked per texture: a scene without this layer leaves
    // its texture unallocated, whatever the size of the scene was.
    if (allocated != prem.size ()) {
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8,
                      prem.width (), prem.height (), 0,
                      GL_BGRA, GL_UNSIGNED_BYTE, prem.constBits ());
        allocated = prem.size ();
    } else {
        // Same size as the existing allocation: overwrite the pixels instead
        // of re-specifying (and reallocating) the whole texture.
        glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0,
                         prem.width (), prem.height (),
                         GL_BGRA, GL_UNSIGNED_BYTE, prem.constBits ());
    }
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setScene (const Scene& scene)
{
    m_sceneRequested = true;
    if (m_glBroken || m_progOwn == nullptr)
        return;
    // Both raster layers are optional (vector fields have no meteo raster,
    // and place names are GL labels): the scene also carries the layer size.
    int lw = scene.w, lh = scene.h;
    if (lw <= 0 || lh <= 0) {
        const QImage& sizeRef = scene.meteo.isNull () ? scene.base : scene.meteo;
        if (sizeRef.isNull ())
            return;
        lw = sizeRef.width ();
        lh = sizeRef.height ();
    }
    m_hasBase = !scene.base.isNull ();
    m_hasMeteo = !scene.meteo.isNull ();
    m_hasFore = !scene.fore.isNull ();
    makeCurrent ();
    if (m_hasBase)
        uploadLayer (m_texBase, m_baseSize, scene.base);
    if (scene.uploadMeteo)
        uploadLayer (m_texMeteo, m_meteoSize, scene.meteo);
    if (scene.uploadFore)
        uploadLayer (m_texFore, m_foreSize, scene.fore);
    m_layerW = lw;
    m_layerH = lh;
    m_margin = scene.margin;
    m_shiftX = m_shiftY = 0.0;
    m_hasScene = true;
    doneCurrent ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setGeomView (double sx, double sy, double cx, double cy)
{
    m_sx = sx;
    m_sy = sy;
    m_cx = cx;
    m_cy = cy;
    update ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setSeaColor (const QColor& c)
{
    m_sea = c;
    update ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setWorldLimits (const QColor& background,
                                  double vNorth, double vSouth)
{
    m_background = background;
    m_vNorth = vNorth;
    m_vSouth = vSouth;
    update ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setShift (double dxPx, double dyPx)
{
    m_shiftX = dxPx;
    m_shiftY = dyPx;
    update ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::uploadSegments (QOpenGLBuffer& vbo, int& count,
                                  const std::vector<LineInstance>& segs)
{
    count = static_cast<int> (segs.size ());
    if (m_glBroken || m_lineProg == nullptr)
        return;
    makeCurrent ();
    vbo.bind ();
    vbo.allocate (segs.empty () ? nullptr
                                : static_cast<const void*> (segs.data ()),
                  static_cast<int> (segs.size () * sizeof (LineInstance)));
    vbo.release ();
    doneCurrent ();
    update ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setIsolines (const std::vector<LineInstance>& segs)
{
    uploadSegments (m_lineVbo, m_isolCount, segs);
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setCoastFill (const std::vector<FillVertex>& verts,
                                const std::vector<uint32_t>& triangles)
{
    m_coastCount = static_cast<int> (triangles.size ());
    if (m_glBroken || m_coastProg == nullptr)
        return;
    makeCurrent ();
    m_coastVbo.bind ();
    m_coastVbo.allocate (verts.empty () ? nullptr : verts.data (),
                         static_cast<int> (verts.size () * sizeof (FillVertex)));
    m_coastVbo.release ();
    // (the index buffer belongs to the vertex array: it is bound when it is drawn)
    m_coastIndices.bind ();
    m_coastIndices.allocate (triangles.empty () ? nullptr : triangles.data (),
                             static_cast<int> (triangles.size () * sizeof (uint32_t)));
    m_coastIndices.release ();
    doneCurrent ();
    update ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setStrokes (const std::vector<LineInstance>& segs)
{
    uploadSegments (m_strokeVbo, m_strokeCount, segs);
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setGrid (const std::vector<LineInstance>& segs)
{
    uploadSegments (m_gridVbo, m_gridCount, segs);
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setMeteoVectors (const std::vector<LineInstance>& segs)
{
    uploadSegments (m_metVbo, m_metCount, segs);
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setMeteoFill (const std::vector<float>& verts)
{
    m_metFillCount = static_cast<int> (verts.size () / 6);
    if (m_glBroken || m_coastProg == nullptr)
        return;
    makeCurrent ();
    m_metFillVbo.bind ();
    m_metFillVbo.allocate (verts.empty () ? nullptr
                                          : static_cast<const void*> (verts.data ()),
                           static_cast<int> (verts.size ()) * static_cast<int> (sizeof (float)));
    m_metFillVbo.release ();
    doneCurrent ();
    update ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setLabels (const std::vector<LabelInstance>& labels)
{
    m_labelCount = static_cast<int> (labels.size ());
    if (m_glBroken || m_labelProg == nullptr)
        return;
    makeCurrent ();
    m_labelVbo.bind ();
    m_labelVbo.allocate (labels.empty () ? nullptr
                          : static_cast<const void *> (labels.data ()),
                         static_cast<int> (labels.size () * sizeof (LabelInstance)));
    m_labelVbo.release ();
    doneCurrent ();
    update ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setLabelAtlas (const QImage& atlas)
{
    if (atlas.isNull ())
        return;
    if (m_glBroken || m_labelProg == nullptr)
        return;
    const QImage prem = atlas.convertToFormat (QImage::Format_ARGB32_Premultiplied);
    makeCurrent ();
    glBindTexture (GL_TEXTURE_2D, m_texAtlas);
    glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
    if (m_atlasSize == prem.size ()) {
        glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, prem.width (), prem.height (),
                         GL_BGRA, GL_UNSIGNED_BYTE, prem.constBits ());
    } else {
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, prem.width (), prem.height (),
                      0, GL_BGRA, GL_UNSIGNED_BYTE, prem.constBits ());
        m_atlasSize = prem.size ();
    }
    m_hasAtlas = true;
    doneCurrent ();
    update ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::setField (const FieldLayer& field)
{
    m_hasField = !field.empty ();
    m_fieldSeparable = m_hasField && field.separable;
    if (m_glBroken || m_fieldProg == nullptr)
        return;
    makeCurrent ();
    if (m_hasField) {
        glBindTexture (GL_TEXTURE_2D, m_texGrid);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_R32F, field.ni, field.nj, 0,
                      GL_RED, GL_FLOAT, field.values.data ());
        m_fieldInterpolate = field.interpolate;
        if (field.separable) {
            // Cylindrical projection: longitude per column, latitude per row.
            glBindTexture (GL_TEXTURE_2D, m_texMapX);
            glTexImage2D (GL_TEXTURE_2D, 0, GL_R32F, field.mapW, 1, 0,
                          GL_RED, GL_FLOAT, field.mapX.data ());
            glBindTexture (GL_TEXTURE_2D, m_texMapY);
            glTexImage2D (GL_TEXTURE_2D, 0, GL_R32F, field.mapH, 1, 0,
                          GL_RED, GL_FLOAT, field.mapY.data ());
        } else {
            glBindTexture (GL_TEXTURE_2D, m_texMap);
            // The per-pixel lon/lat mapping texture is the big one (half the
            // layer in x and y): overwrite it instead of reallocating when
            // it already has storage of the right size.
            if (field.mapW == m_mapTexW && field.mapH == m_mapTexH) {
                glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, field.mapW, field.mapH,
                                 GL_RG, GL_FLOAT, field.map.data ());
            } else {
                glTexImage2D (GL_TEXTURE_2D, 0, GL_RG32F,
                              field.mapW, field.mapH, 0,
                              GL_RG, GL_FLOAT, field.map.data ());
                m_mapTexW = field.mapW;
                m_mapTexH = field.mapH;
            }
        }
        glBindTexture (GL_TEXTURE_2D, m_texLut);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA32F, FieldLayer::kLutSize, 1, 0,
                      GL_RGBA, GL_FLOAT, field.lut.data ());
        m_fieldNi = field.ni;
        m_fieldNj = field.nj;
        m_fieldLon0 = field.lon0;
        m_fieldLat0 = field.lat0;
        m_fieldDlon = field.dlon;
        m_fieldDlat = field.dlat;
        m_fieldVmin = field.vmin;
        m_fieldVmax = field.vmax;
    }
    doneCurrent ();
    update ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::drawFillGeometry (QOpenGLBuffer& vbo, int count)
{
    m_coastProg->bind ();
    applyGeomView (m_coastProg, m_u.coastViewport, m_u.coastCentre,
                   m_u.coastScale);
    vbo.bind ();
    glEnableVertexAttribArray (0);
    glEnableVertexAttribArray (1);
    glVertexAttribDivisor (0, 0);
    glVertexAttribDivisor (1, 0);   // the line draws set 1..3 to divisor 1
    glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 24, nullptr);
    glVertexAttribPointer (1, 4, GL_FLOAT, GL_FALSE, 24,
                           reinterpret_cast<void *> (8));
    glDrawArrays (GL_TRIANGLES, 0, count);
    glDisableVertexAttribArray (0);
    glDisableVertexAttribArray (1);
}

//-------------------------------------------------------------------------------
void MapGLCanvas::drawCoastFill ()
{
    m_coastProg->bind ();
    applyGeomView (m_coastProg, m_u.coastViewport, m_u.coastCentre,
                   m_u.coastScale);
    m_coastVbo.bind ();
    m_coastIndices.bind ();
    glEnableVertexAttribArray (0);
    glEnableVertexAttribArray (1);
    glVertexAttribDivisor (0, 0);
    glVertexAttribDivisor (1, 0);   // the line draws set 1..3 to divisor 1
    glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, sizeof (FillVertex), nullptr);
    glVertexAttribPointer (1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof (FillVertex),
                           reinterpret_cast<const void *> (offsetof (FillVertex, r)));
    glDrawElements (GL_TRIANGLES, m_coastCount, GL_UNSIGNED_INT, nullptr);
    glDisableVertexAttribArray (0);
    glDisableVertexAttribArray (1);
    m_coastIndices.release ();
}

//-------------------------------------------------------------------------------
void MapGLCanvas::drawMeteoFill ()
{
    drawFillGeometry (m_metFillVbo, m_metFillCount);
}

//-------------------------------------------------------------------------------
// Place the geometry programs' view uniforms: the projection-units transform
// from Projection::projUnits / screenScales.
//-------------------------------------------------------------------------------
void MapGLCanvas::applyGeomView (QOpenGLShaderProgram *prog, int viewport,
                                 int centre, int scale)
{
    prog->setUniformValue (viewport, float (width ()), float (height ()));
    prog->setUniformValue (centre, float (m_cx), float (m_cy));
    prog->setUniformValue (scale, float (m_sx), float (m_sy));
}

//-------------------------------------------------------------------------------
void MapGLCanvas::drawLabels ()
{
    m_labelProg->bind ();
    applyGeomView (m_labelProg, m_u.labelViewport, m_u.labelCentre,
                   m_u.labelScale);
    m_labelProg->setUniformValue (m_u.labelAtlas, 0);
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, m_texAtlas);

    m_labelCornerVbo.bind ();
    glEnableVertexAttribArray (0);
    glVertexAttribDivisor (0, 0);
    glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);

    m_labelVbo.bind ();
    const int stride = int (sizeof (LabelInstance));
    for (int loc = 1; loc <= 4; loc++) {
        glEnableVertexAttribArray (loc);
        glVertexAttribDivisor (loc, 1);
    }
    glVertexAttribPointer (1, 4, GL_FLOAT, GL_FALSE, stride,
                           reinterpret_cast<const void *> (offsetof (LabelInstance, u)));
    glVertexAttribPointer (2, 4, GL_FLOAT, GL_FALSE, stride,
                           reinterpret_cast<const void *> (offsetof (LabelInstance, w)));
    glVertexAttribPointer (3, 4, GL_FLOAT, GL_FALSE, stride,
                           reinterpret_cast<const void *> (offsetof (LabelInstance, u1)));
    glVertexAttribPointer (4, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride,
                           reinterpret_cast<const void *> (offsetof (LabelInstance, r)));
    glDrawArraysInstanced (GL_TRIANGLE_STRIP, 0, 4, m_labelCount);
    for (int loc = 1; loc <= 4; loc++) {
        glVertexAttribDivisor (loc, 0);
        glDisableVertexAttribArray (loc);
    }
    glDisableVertexAttribArray (0);
}

//-------------------------------------------------------------------------------
// One draw call for a whole set of segments: the four quad corners are
// static, the per-segment endpoints/colour come from the instance buffer
// (divisor 1).
//-------------------------------------------------------------------------------
void MapGLCanvas::drawSegments (QOpenGLBuffer& vbo, int count)
{
    m_lineProg->bind ();
    applyGeomView (m_lineProg, m_u.lineViewport, m_u.lineCentre, m_u.lineScale);
    m_lineProg->setUniformValue (m_u.linePixelRatio,
                                 float (devicePixelRatioF ()));

    m_lineCornerVbo.bind ();
    glEnableVertexAttribArray (0);
    glVertexAttribDivisor (0, 0);
    glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);

    vbo.bind ();
    const int stride = int (sizeof (LineInstance));
    glEnableVertexAttribArray (1);
    glEnableVertexAttribArray (2);
    glEnableVertexAttribArray (3);
    glEnableVertexAttribArray (4);
    glVertexAttribPointer (1, 2, GL_FLOAT, GL_FALSE, stride, nullptr);
    glVertexAttribPointer (2, 2, GL_FLOAT, GL_FALSE, stride,
                           reinterpret_cast<const void *> (offsetof (LineInstance, x1)));
    glVertexAttribPointer (3, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride,
                           reinterpret_cast<const void *> (offsetof (LineInstance, r)));
    glVertexAttribPointer (4, 1, GL_FLOAT, GL_FALSE, stride,
                           reinterpret_cast<const void *> (offsetof (LineInstance, w)));
    glVertexAttribDivisor (1, 1);
    glVertexAttribDivisor (2, 1);
    glVertexAttribDivisor (3, 1);
    glVertexAttribDivisor (4, 1);
    glDrawArraysInstanced (GL_TRIANGLE_STRIP, 0, 4, count);
    glVertexAttribDivisor (1, 0);
    glVertexAttribDivisor (2, 0);
    glVertexAttribDivisor (3, 0);
    glVertexAttribDivisor (4, 0);
    glDisableVertexAttribArray (1);
    glDisableVertexAttribArray (2);
    glDisableVertexAttribArray (3);
    glDisableVertexAttribArray (4);
    glDisableVertexAttribArray (0);
}

//-------------------------------------------------------------------------------
void MapGLCanvas::resizeGL (int, int)
{
    // Viewport is set per paint; nothing to reallocate (textures are
    // layer-sized, not widget-sized).
}

//-------------------------------------------------------------------------------
void MapGLCanvas::paintGL ()
{
    if (m_glBroken || m_progOwn == nullptr)
        return;

    // Opt-in frame timing (XYGRIB_GL_PROFILE=1), reported with the phase
    // timings in Terrain::renderLayersGL().
    static const bool profile = qEnvironmentVariableIsSet ("XYGRIB_GL_PROFILE");
    QElapsedTimer frameTimer;
    if (profile)
        frameTimer.start ();

    m_vao.bind ();

    // The framebuffer is devicePixelRatio times the widget size.
    const int fbW = int (width () * devicePixelRatioF ());
    const int fbH = int (height () * devicePixelRatioF ());
    glViewport (0, 0, fbW, fbH);
    // No base image on the GSHHS path: the sea is a plain clear, limited to
    // the band between the two poles; the background colour fills the rest,
    // like GshhsReader::drawBackground() does on the raster path.
    glDisable (GL_SCISSOR_TEST);
    glClearColor (float (m_background.redF ()), float (m_background.greenF ()),
                  float (m_background.blueF ()), 1.0f);
    glClear (GL_COLOR_BUFFER_BIT);
    auto toFramebufferY = [&] (double v) {
        // Distance from the bottom edge, as glScissor wants it.
        const double y = (height () / 2.0 + m_sy * (v - m_cy))
                         * devicePixelRatioF ();
        return int (qBound (0.0, y, double (fbH)));
    };
    const int seaBottom = toFramebufferY (m_vSouth);
    const int seaTop    = toFramebufferY (m_vNorth);
    if (seaTop > seaBottom) {
        glEnable (GL_SCISSOR_TEST);
        glScissor (0, seaBottom, fbW, seaTop - seaBottom);
        glClearColor (float (m_sea.redF ()), float (m_sea.greenF ()),
                      float (m_sea.blueF ()), 1.0f);
        glClear (GL_COLOR_BUFFER_BIT);
        glDisable (GL_SCISSOR_TEST);
    }

    // Widget window inside the margin-padded layer: uv*widget/layer plus
    // the margin and the pan shift, both in layer pixels.
    const float lw = float (m_layerW), lh = float (m_layerH);
    const double biasX = double (m_margin) + m_shiftX;
    const double biasY = double (m_margin) + m_shiftY;

    // Textured layer: every draw must re-bind the composite program and the
    // quad VBO, because the geometry blocks below leave their own program
    // and attribute layout bound. Uniforms are set under the bind (glUniform
    // applies to the currently bound program).
    auto drawTexLayer = [&] (unsigned int tex) {
        m_progOwn->bind ();
        m_progOwn->setUniformValue (m_u.tex, 0);
        m_progOwn->setUniformValue (m_u.uvScale,
                                    float (width ()) / lw,
                                    float (height ()) / lh);
        m_progOwn->setUniformValue (m_u.uvBias,
                                    float (biasX) / lw, float (biasY) / lh);
        m_vbo.bind ();
        glEnableVertexAttribArray (0);
        glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glBindTexture (GL_TEXTURE_2D, tex);
        glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
    };

    if (m_hasBase) {
        // Opaque background image (RANGS reader).
        glDisable (GL_BLEND);
        drawTexLayer (m_texBase);
    }

    // Coast fill over the sea-coloured background, then the covered-zone
    // rectangle (same flat-colour triangles, translucent).
    if (m_coastCount > 0 && m_coastProg != nullptr) {
        glEnable (GL_BLEND);
        glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        drawCoastFill ();
    }
    if (m_metFillCount > 0 && m_coastProg != nullptr) {
        glEnable (GL_BLEND);
        glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        drawMeteoFill ();
    }

    // Scalar-field colormap over the background, transparent where undefined.
    if (m_hasField && m_fieldProg != nullptr) {
        glEnable (GL_BLEND);
        glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        m_fieldProg->bind ();
        m_fieldProg->setUniformValue (m_u.fieldUvScale,
                                      float (width ()) / lw, float (height ()) / lh);
        m_fieldProg->setUniformValue (m_u.fieldUvBias,
                                      float (biasX) / lw, float (biasY) / lh);
        m_fieldProg->setUniformValue (m_u.fieldGridSize,
                                      float (m_fieldNi), float (m_fieldNj));
        m_fieldProg->setUniformValue (m_u.fieldGeo,
                                      float (m_fieldLon0), float (m_fieldLat0),
                                      float (m_fieldDlon), float (m_fieldDlat));
        m_fieldProg->setUniformValue (m_u.fieldVRange,
                                      float (m_fieldVmin), float (m_fieldVmax));
        glActiveTexture (GL_TEXTURE0);
        glBindTexture (GL_TEXTURE_2D, m_texGrid);
        m_fieldProg->setUniformValue (m_u.fieldGrid, 0);
        if (m_fieldSeparable) {
            glActiveTexture (GL_TEXTURE1);
            glBindTexture (GL_TEXTURE_2D, m_texMapX);
            m_fieldProg->setUniformValue (m_u.fieldMapX, 1);
            glActiveTexture (GL_TEXTURE2);
            glBindTexture (GL_TEXTURE_2D, m_texMapY);
            m_fieldProg->setUniformValue (m_u.fieldMapY, 2);
            glActiveTexture (GL_TEXTURE3);
            glBindTexture (GL_TEXTURE_2D, m_texLut);
            m_fieldProg->setUniformValue (m_u.fieldLut, 3);
        } else {
            glActiveTexture (GL_TEXTURE1);
            glBindTexture (GL_TEXTURE_2D, m_texMap);
            m_fieldProg->setUniformValue (m_u.fieldMap, 1);
            glActiveTexture (GL_TEXTURE2);
            glBindTexture (GL_TEXTURE_2D, m_texLut);
            m_fieldProg->setUniformValue (m_u.fieldLut, 2);
        }
        m_fieldProg->setUniformValue (m_u.fieldInterpolate,
                                      m_fieldInterpolate ? 1 : 0);
        m_fieldProg->setUniformValue (m_u.fieldSeparable,
                                      m_fieldSeparable ? 1 : 0);
        glActiveTexture (GL_TEXTURE0);
        m_fieldVbo.bind ();
        glEnableVertexAttribArray (0);
        glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
        glDisableVertexAttribArray (0);
    }

    // Meteo raster layer (colormap fills), when there is one. It is opaque
    // wherever there is data, so everything else goes above it.
    if (m_hasMeteo) {
        glEnable (GL_BLEND);
        glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        drawTexLayer (m_texMeteo);
    }

    // Isolines: GL line geometry over the colormap, as in raster.
    if (m_isolCount > 0 && m_lineProg != nullptr) {
        glEnable (GL_BLEND);
        glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        drawSegments (m_lineVbo, m_isolCount);
    }

    // Meteo vectors (arrows): instanced geometry on top of the raster layer,
    // placed by the view uniforms so a pan never re-uploads them.
    if (m_metCount > 0 && m_lineProg != nullptr) {
        glEnable (GL_BLEND);
        glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        drawSegments (m_metVbo, m_metCount);
    }

    // Meteo labels (isoline values, H/L marks, temperatures) stay readable
    // only above the isolines and the arrows.
    if (m_hasFore) {
        glEnable (GL_BLEND);
        glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        drawTexLayer (m_texFore);
        glDisableVertexAttribArray (0);
    }

    // Strokes (coast outlines, borders, rivers) above the meteo layer, then
    // the lon/lat grid on top of them (painter order from the raster path).
    glEnable (GL_BLEND);
    glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    if (m_strokeCount > 0 && m_lineProg != nullptr)
        drawSegments (m_strokeVbo, m_strokeCount);
    if (m_gridCount > 0 && m_lineProg != nullptr)
        drawSegments (m_gridVbo, m_gridCount);

    glDisableVertexAttribArray (0);

    // Map labels (place names, city dots) as textured quads on top.
    if (m_labelCount > 0 && m_hasAtlas && m_labelProg != nullptr) {
        glEnable (GL_BLEND);
        glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        drawLabels ();
    }

    m_painted = true;

    if (profile) {
        qInfo ().nospace () << "  paintGL: "
                            << frameTimer.nsecsElapsed () / 1.0e6 << " ms ("
                            << width () << "x" << height () << ", "
                            << m_isolCount << " isoline segments)";
    }
}

//===============================================================================
SelectOverlay::SelectOverlay (QWidget *parent)
    : QWidget (parent)
{
    setAttribute (Qt::WA_TransparentForMouseEvents, true);
    setAttribute (Qt::WA_NoSystemBackground, true);
    setAttribute (Qt::WA_TranslucentBackground, true);
}

//-------------------------------------------------------------------------------
void SelectOverlay::paintEvent (QPaintEvent*)
{
    if (!drawFn)
        return;
    QPainter pnt (this);
    pnt.setRenderHint (QPainter::Antialiasing, true);
    drawFn (pnt);
}