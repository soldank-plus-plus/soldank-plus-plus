module;

#include "rendering/shaders/ShaderSources.hpp"

#include <glad/glad.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <array>
#include <map>
#include <string>
#include <vector>

export module TextRenderer;

import Extern.Glm;
import Shader;

import Extern.Spdlog;

export namespace Soldank
{
struct Character
{
    unsigned int texture_id; // ID handle of the glyph texture
    glm::ivec2 size;         // Size of glyph
    glm::ivec2 bearing;      // Offset from baseline to left/top of glyph
    unsigned int advance;    // Offset to advance to next glyph
};

class TextRenderer
{
public:
    TextRenderer(const std::string& file_path, unsigned int font_height);
    ~TextRenderer();

    // it's not safe to be able to copy/move this because we would also need to take care of the
    // created OpenGL buffers and textures
    TextRenderer(const TextRenderer&) = delete;
    TextRenderer& operator=(TextRenderer other) = delete;
    TextRenderer(TextRenderer&&) = delete;
    TextRenderer& operator=(TextRenderer&& other) = delete;

    void Render(std::string text,
                float x,
                float y,
                float scale,
                glm::vec3 color,
                glm::vec2 window_dimensions,
                float alpha = 1.0F);
    // Unscaled width in pixels.
    float GetWidth(const std::string& text) const;

private:
    Shader shader_;
    std::map<char, Character> characters_;

    unsigned int vbo_;
};
} // namespace Soldank

namespace Soldank
{
TextRenderer::TextRenderer(const std::string& file_path, unsigned int font_height)
    : shader_(ShaderSources::FONT_VERTEX_SHADER_SOURCE, ShaderSources::FONT_FRAGMENT_SHADER_SOURCE)
{
    FT_Library ft = nullptr;
    // All functions return a value different than 0 whenever an error occurred
    if (FT_Init_FreeType(&ft) != 0) {
        Spdlog::error("ERROR::FREETYPE: Could not init FreeType Library");
    }

    if (file_path.empty()) {
        Spdlog::error("ERROR::FREETYPE: Failed to load file_path");
    }

    // load font as face
    FT_Face face = nullptr;
    if (FT_New_Face(ft, file_path.c_str(), 0, &face) != 0) {
        Spdlog::error("ERROR::FREETYPE: Failed to load font");
    } else {
        // set size to load glyphs as
        FT_Set_Pixel_Sizes(face, 0, font_height);

        // disable byte-alignment restriction
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

        // load first 128 characters of ASCII set
        for (unsigned char c = 0; c < 128; c++) {
            // Load character glyph
            if (FT_Load_Char(face, c, FT_LOAD_RENDER) != 0) {
                Spdlog::error("ERROR::FREETYTPE: Failed to load Glyph");
                continue;
            }
            // generate texture
            unsigned int texture = 0;
            glActiveTexture(GL_TEXTURE0);
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_2D, texture);
#ifdef __EMSCRIPTEN__
            constexpr GLenum GLYPH_TEXTURE_INTERNAL_FORMAT = 0x8229; // GL_R8
            constexpr GLenum GLYPH_TEXTURE_FORMAT = GL_RED;
#else
            constexpr GLenum GLYPH_TEXTURE_INTERNAL_FORMAT = GL_RED;
            constexpr GLenum GLYPH_TEXTURE_FORMAT = GL_RED;
#endif
            const GLsizei glyph_width = static_cast<GLsizei>(face->glyph->bitmap.width);
            const GLsizei glyph_height = static_cast<GLsizei>(face->glyph->bitmap.rows);
            const bool has_glyph_bitmap = glyph_width > 0 && glyph_height > 0;
            const std::array<unsigned char, 1> empty_glyph = { 0 };
            glTexImage2D(GL_TEXTURE_2D,
                         0,
                         GLYPH_TEXTURE_INTERNAL_FORMAT,
                         has_glyph_bitmap ? glyph_width : 1,
                         has_glyph_bitmap ? glyph_height : 1,
                         0,
                         GLYPH_TEXTURE_FORMAT,
                         GL_UNSIGNED_BYTE,
                         has_glyph_bitmap ? face->glyph->bitmap.buffer : empty_glyph.data());
            // set texture options
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            // now store character for later use
            Character character = { texture,
                                    glm::ivec2(face->glyph->bitmap.width, face->glyph->bitmap.rows),
                                    glm::ivec2(face->glyph->bitmap_left, face->glyph->bitmap_top),
                                    static_cast<unsigned int>(face->glyph->advance.x) };
            characters_.insert({ c, character });
        }
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    // destroy FreeType once we're finished
    FT_Done_Face(face);
    FT_Done_FreeType(ft);

    vbo_ = 0;
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 6 * 4, nullptr, GL_DYNAMIC_DRAW);
}

TextRenderer::~TextRenderer()
{
    glDeleteBuffers(1, &vbo_);
    for (auto [symbol, character] : characters_) {
        glDeleteTextures(1, &character.texture_id);
    }
}

float TextRenderer::GetWidth(const std::string& text) const
{
    float width = 0.0F;
    for (const char symbol : text) {
        if (const auto character = characters_.find(symbol); character != characters_.end()) {
            width += static_cast<float>(character->second.advance >> 6U);
        }
    }
    return width;
}

void TextRenderer::Render(std::string text,
                          float x,
                          float y,
                          float scale,
                          glm::vec3 color,
                          glm::vec2 window_dimensions,
                          float alpha)
{
    // activate corresponding render state
    shader_.Use();
    shader_.SetVec3("textColor", color);
    shader_.SetFloat("textAlpha", alpha);
    glm::mat4 projection = glm::ortho(0.0F, window_dimensions.x, 0.0F, window_dimensions.y);
    shader_.SetMatrix4("projection", projection);

    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(2);
    glVertexAttrib4f(1, 1.0F, 1.0F, 1.0F, 1.0F);
    glVertexAttrib2f(2, 0.0F, 0.0F);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);

    // iterate through all characters
    std::string::const_iterator c;
    for (c = text.begin(); c != text.end(); c++) {
        auto character = characters_.find(*c);
        if (character == characters_.end()) {
            continue;
        }
        Character ch = character->second;

        if (ch.size.x <= 0 || ch.size.y <= 0) {
            x += (float)(ch.advance >> 6) * scale;
            continue;
        }

        float xpos = x + (float)ch.bearing.x * scale;
        float ypos = y - (float)(ch.size.y - ch.bearing.y) * scale;

        float w = (float)ch.size.x * scale;
        float h = (float)ch.size.y * scale;
        // update VBO for each character
        std::array<std::array<float, 4>, 6> vertices = { { { xpos, ypos + h, 0.0, 0.0 },
                                                           { xpos, ypos, 0.0, 1.0 },
                                                           { xpos + w, ypos, 1.0, 1.0 },

                                                           { xpos, ypos + h, 0.0, 0.0 },
                                                           { xpos + w, ypos, 1.0, 1.0 },
                                                           { xpos + w, ypos + h, 1.0, 0.0 } } };
        // render glyph texture over quad
        glBindTexture(GL_TEXTURE_2D, ch.texture_id);
        glBufferSubData(GL_ARRAY_BUFFER, 0, 6ULL * 4 * sizeof(float), vertices.data());

        // render quad
        glDrawArrays(GL_TRIANGLES, 0, 6);
        // now advance cursors for next glyph (note that advance is number of 1/64 pixels)
        x += (float)(ch.advance >> 6) *
             scale; // bitshift by 6 to get value in pixels (2^6 = 64 (divide
                    // amount of 1/64th pixels by 64 to get amount of pixels))
    }
}
} // namespace Soldank
