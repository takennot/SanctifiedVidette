#pragma once

#include "glbinding/gl/gl.h"

// Owns the offscreen framebuffer displayed by the dockable scene window.
class ViewportTarget
{
    public:
        bool resize(int width, int height);
        void begin() const;
        void resolve() const;
        void shutdown();

        gl::GLuint texture() const
        {
            return texture_;
        }

        int width() const
        {
            return width_;
        }

        int height() const
        {
            return height_;
        }

    private:
        gl::GLuint renderFramebuffer_ = 0;
        gl::GLuint colorBuffer_ = 0;
        gl::GLuint depthStencilBuffer_ = 0;
        gl::GLuint resolveFramebuffer_ = 0;
        gl::GLuint texture_ = 0;
        int width_ = 0;
        int height_ = 0;
        bool ready_ = false;
};
