#pragma once

#include "glbinding/gl/gl.h"

// so, since now we use docking, now we gotta render world to a texture, and then make imgui render that texture

// Owns the offscreen framebuffer displayed by the dockable scene window.
class ViewportTarget
{
    public:
        bool resize(int width, int height);
        void begin() const;
        void resolve() const;
        // make separate cleanup so that it happens before glfw
        void shutdown();

        // expose id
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
        // the render target
        gl::GLuint renderFramebuffer_ = 0;
        // render buffers
        gl::GLuint colorBuffer_ = 0;
        gl::GLuint depthStencilBuffer_ = 0;
        // references texture_, 2d color texture usable by imgui
        gl::GLuint resolveFramebuffer_ = 0;
        gl::GLuint texture_ = 0;
        int width_ = 0;
        int height_ = 0;
        bool ready_ = false;
};
