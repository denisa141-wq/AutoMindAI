// =============================================================================
// AutoMindAI Assistant — Visual Appearance Definition (C++20)
// Photorealistic-inspired feminine avatar: silver-white hair, blue eyes,
// fair skin, light silver-blue lace dress.
// =============================================================================

#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace AutoMindAI::Avatar {

// ---------------------------------------------------------------------------
// Color (linear RGB 0..1)
// ---------------------------------------------------------------------------
struct Color {
    float r = 0.f, g = 0.f, b = 0.f, a = 1.f;

    static Color fromHex(std::uint32_t hex, float alpha = 1.f) {
        return {
            static_cast<float>((hex >> 16) & 0xFF) / 255.f,
            static_cast<float>((hex >> 8) & 0xFF) / 255.f,
            static_cast<float>(hex & 0xFF) / 255.f,
            alpha
        };
    }
};

// ---------------------------------------------------------------------------
// Material parameters
// ---------------------------------------------------------------------------
struct Material {
    Color baseColor;
    float metallic = 0.0f;
    float roughness = 0.45f;
    float specular = 0.5f;
    float subsurface = 0.0f;
    float clearcoat = 0.0f;
    float clearcoatRoughness = 0.0f;
    float emissiveIntensity = 0.0f;
    Color emissiveColor{0, 0, 0, 1};
};

// ---------------------------------------------------------------------------
// Detailed visual identity of the assistant
// ---------------------------------------------------------------------------
struct AssistantAppearance {
    std::string name = "AutoMindAI Companion";
    std::string gender = "female";
    float ageApprox = 24.0f;

    struct Proportions {
        float headHeight = 1.00f;
        float headWidth = 0.78f;
        float headDepth = 0.85f;
        float neckLength = 0.28f;
        float neckWidth = 0.32f;
        float shoulderWidth = 1.55f;
        float torsoLength = 1.85f;
        float bustWidth = 1.10f;
        float waistWidth = 0.85f;
        float hipWidth = 1.15f;
        float overallHeight = 7.5f;
    } proportions;

    struct Face {
        Color skinBase = Color::fromHex(0xE8C4B0);
        Color skinShadow = Color::fromHex(0xC89A82);
        Color skinHighlight = Color::fromHex(0xF5D9C8);
        float subsurfaceStrength = 0.55f;
        float skinRoughness = 0.42f;

        Color irisOuter = Color::fromHex(0x4A7BB8);
        Color irisInner = Color::fromHex(0x8FB8E8);
        Color pupil = Color::fromHex(0x1A1A2E);
        Color sclera = Color::fromHex(0xF8F6F2);
        Color eyelash = Color::fromHex(0x2C2C2C);
        float eyeSize = 0.18f;
        float eyeSpacing = 0.38f;
        float eyeVerticalPos = 0.12f;
        float irisSizeRatio = 0.42f;

        Color browColor = Color::fromHex(0xD8DCE4);
        float browThickness = 0.025f;
        float browArch = 0.35f;

        float noseLength = 0.28f;
        float noseWidth = 0.14f;
        float noseBridgeHeight = 0.08f;

        Color lipColor = Color::fromHex(0xC97B7B);
        Color lipHighlight = Color::fromHex(0xE8A8A8);
        float lipFullness = 0.65f;
        float mouthWidth = 0.32f;
        float mouthVerticalPos = -0.22f;

        float cheekboneProminence = 0.45f;
        float jawSoftness = 0.70f;
        float chinPointiness = 0.25f;
    } face;

    struct Hair {
        Color primary = Color::fromHex(0xE8EEF5);
        Color secondary = Color::fromHex(0xC8D0DC);
        Color rootDarken = Color::fromHex(0xB0B8C4);
        float length = 2.8f;
        float volume = 0.85f;
        float waveAmplitude = 0.18f;
        float waveFrequency = 2.4f;
        float shine = 0.65f;
        float roughness = 0.28f;
        int strandLayers = 4;
        bool hasBangs = false;
        bool sidePart = true;
        float partOffset = 0.08f;
    } hair;

    struct Clothing {
        Color dressBase = Color::fromHex(0xC8D8E8);
        Color laceAccent = Color::fromHex(0xA8C0D8);
        Color embroidery = Color::fromHex(0xE0ECF5);
        Color pendant = Color::fromHex(0xB0C8E0);
        float metallicLace = 0.15f;
        float roughnessFabric = 0.55f;
        float transparencyLace = 0.35f;
        bool hasCrossPendant = true;
        float pendantSize = 0.12f;
    } clothing;

    struct Details {
        bool subtleMakeup = true;
        Color blush = Color::fromHex(0xE8A0A0, 0.25f);
        Color eyeshadow = Color::fromHex(0xA0B8D0, 0.15f);
        float eyelashLength = 0.04f;
        bool hasNecklace = true;
    } details;

    Material skinMaterial() const {
        Material m;
        m.baseColor = face.skinBase;
        m.roughness = face.skinRoughness;
        m.subsurface = face.subsurfaceStrength;
        m.specular = 0.35f;
        return m;
    }

    Material hairMaterial() const {
        Material m;
        m.baseColor = hair.primary;
        m.roughness = hair.roughness;
        m.specular = hair.shine;
        m.clearcoat = 0.3f;
        m.clearcoatRoughness = 0.15f;
        return m;
    }

    Material dressMaterial() const {
        Material m;
        m.baseColor = clothing.dressBase;
        m.roughness = clothing.roughnessFabric;
        m.metallic = clothing.metallicLace;
        m.specular = 0.4f;
        return m;
    }

    Material irisMaterial() const {
        Material m;
        m.baseColor = face.irisOuter;
        m.roughness = 0.15f;
        m.specular = 0.8f;
        return m;
    }
};

// ---------------------------------------------------------------------------
// Minimal procedural geometry types.
// Coordinates: Y is vertical, +Z points forward.
// ---------------------------------------------------------------------------
struct Vec3 {
    float x = 0, y = 0, z = 0;

    Vec3 operator+(const Vec3& o) const {
        return {x + o.x, y + o.y, z + o.z};
    }

    Vec3 operator*(float s) const {
        return {x * s, y * s, z * s};
    }
};

struct Vertex {
    Vec3 position;
    Vec3 normal;
    float u = 0, v = 0;
};

// Generates a low-detail ellipsoid head and placeholder eye spheres.
// This is a prototype mesh, not a production-ready realistic human head.
// Returns a triangle list (every 3 vertices form one triangle).
inline std::vector<Vertex> buildStylizedHead(
    const AssistantAppearance& app,
    int segments = 32)
{
    std::vector<Vertex> verts;

    if (segments < 3) {
        return verts;
    }

    const float hx = app.proportions.headWidth * 0.5f;
    const float hy = app.proportions.headHeight * 0.5f;
    const float hz = app.proportions.headDepth * 0.5f;
    constexpr float pi = 3.14159265358979323846f;

    auto addTriangle = [&](const Vec3& a, const Vec3& b, const Vec3& c) {
        Vec3 n{
            (a.x + b.x + c.x) / 3.f,
            (a.y + b.y + c.y) / 3.f,
            (a.z + b.z + c.z) / 3.f
        };

        const float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        if (len > 1e-6f) {
            n = n * (1.f / len);
        }

        verts.push_back({a, n, 0.f, 0.f});
        verts.push_back({b, n, 0.f, 0.f});
        verts.push_back({c, n, 0.f, 0.f});
    };

    auto headPosition = [&](float theta, float phi) -> Vec3 {
        return {
            hx * std::sin(theta) * std::cos(phi),
            hy * std::cos(theta),
            hz * std::sin(theta) * std::sin(phi)
        };
    };

    // Ellipsoid head.
    for (int i = 0; i < segments; ++i) {
        const float theta0 = (static_cast<float>(i) / segments) * pi;
        const float theta1 = (static_cast<float>(i + 1) / segments) * pi;

        for (int j = 0; j < segments; ++j) {
            const float phi0 = (static_cast<float>(j) / segments) * 2.f * pi;
            const float phi1 = (static_cast<float>(j + 1) / segments) * 2.f * pi;

            const Vec3 p00 = headPosition(theta0, phi0);
            const Vec3 p01 = headPosition(theta0, phi1);
            const Vec3 p10 = headPosition(theta1, phi0);
            const Vec3 p11 = headPosition(theta1, phi1);

            addTriangle(p00, p10, p11);
            addTriangle(p00, p11, p01);
        }
    }

    // Placeholder eye spheres. A production face should use proper eye sockets,
    // eyelids, iris geometry, UVs and anatomically correct normals.
    auto addEye = [&](float side) {
        const float eyeX = app.face.eyeSpacing * 0.5f * side;
        const float eyeY = app.face.eyeVerticalPos;
        const float eyeZ = hz * 0.85f;
        const float radius = app.face.eyeSize * 0.5f;
        constexpr int eyeSegments = 8;

        auto eyePosition = [&](float theta, float phi) -> Vec3 {
            return {
                eyeX + radius * std::sin(theta) * std::cos(phi),
                eyeY + radius * std::cos(theta),
                eyeZ + radius * std::sin(theta) * std::sin(phi)
            };
        };

        for (int i = 0; i < eyeSegments; ++i) {
            const float t0 = (static_cast<float>(i) / eyeSegments) * pi;
            const float t1 = (static_cast<float>(i + 1) / eyeSegments) * pi;

            for (int j = 0; j < eyeSegments; ++j) {
                const float p0 = (static_cast<float>(j) / eyeSegments) * 2.f * pi;
                const float p1 = (static_cast<float>(j + 1) / eyeSegments) * 2.f * pi;

                const Vec3 a = eyePosition(t0, p0);
                const Vec3 b = eyePosition(t1, p0);
                const Vec3 c = eyePosition(t1, p1);
                const Vec3 d = eyePosition(t0, p1);

                addTriangle(a, b, c);
                addTriangle(a, c, d);
            }
        }
    };

    addEye(-1.f);
    addEye(1.f);

    return verts;
}

// ---------------------------------------------------------------------------
// Canonical default appearance
// ---------------------------------------------------------------------------
inline AssistantAppearance createDefaultAssistantAppearance() {
    AssistantAppearance app;

    app.face.skinBase = Color::fromHex(0xE8C4B0);
    app.face.irisOuter = Color::fromHex(0x5B8FCB);
    app.face.irisInner = Color::fromHex(0xA3C8F0);
    app.face.lipColor = Color::fromHex(0xC07070);
    app.hair.primary = Color::fromHex(0xE8EEF5);
    app.hair.secondary = Color::fromHex(0xC5CDD8);
    app.clothing.dressBase = Color::fromHex(0xC8D8E8);

    return app;
}

} // namespace AutoMindAI::Avatar
