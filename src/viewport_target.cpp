#include "viewport_target.hpp"
#include <algorithm>
#include <iostream>

// allocate once, reallocate when needed
bool ViewportTarget::resize(int width, int height)
{
    // reject zero/negative dimensions
    if (width <= 0 || height <= 0)
    {
        return false;
    }

    // if ready & dimensions match, return
    if (ready_ && width == width_ && height == height_)
    {
        return true;
    }

    // gen obj names
    if (!renderFramebuffer_)
    {
        gl::glGenFramebuffers(1, &renderFramebuffer_);
        gl::glGenRenderbuffers(1, &colorBuffer_);
        gl::glGenRenderbuffers(1, &depthStencilBuffer_);
        gl::glGenFramebuffers(1, &resolveFramebuffer_);
        gl::glGenTextures(1, &texture_);
    }

    width_ = width;
    height_ = height;

    gl::GLint maxSamples = 0;
    gl::glGetIntegerv(gl::GL_MAX_SAMPLES, &maxSamples);
    const gl::GLsizei samples = std::min(4, maxSamples);

    gl::glBindFramebuffer(gl::GL_FRAMEBUFFER, renderFramebuffer_);
    gl::glBindRenderbuffer(gl::GL_RENDERBUFFER, colorBuffer_);
    gl::glRenderbufferStorageMultisample(gl::GL_RENDERBUFFER, samples, gl::GL_RGB8, width, height);
    gl::glFramebufferRenderbuffer(gl::GL_FRAMEBUFFER, gl::GL_COLOR_ATTACHMENT0, gl::GL_RENDERBUFFER, colorBuffer_);

    gl::glBindRenderbuffer(gl::GL_RENDERBUFFER, depthStencilBuffer_);
    gl::glRenderbufferStorageMultisample(gl::GL_RENDERBUFFER, samples, gl::GL_DEPTH24_STENCIL8, width, height);
    gl::glFramebufferRenderbuffer(gl::GL_FRAMEBUFFER, gl::GL_DEPTH_STENCIL_ATTACHMENT, gl::GL_RENDERBUFFER, depthStencilBuffer_);
    gl::glDrawBuffer(gl::GL_COLOR_ATTACHMENT0);
    gl::glReadBuffer(gl::GL_COLOR_ATTACHMENT0);
    const bool renderComplete = gl::glCheckFramebufferStatus(gl::GL_FRAMEBUFFER) == gl::GL_FRAMEBUFFER_COMPLETE;

    gl::glBindTexture(gl::GL_TEXTURE_2D, texture_);
    gl::glTexImage2D(gl::GL_TEXTURE_2D, 0, gl::GL_RGB8, width, height, 0, gl::GL_RGB, gl::GL_UNSIGNED_BYTE, nullptr);
    gl::glTexParameteri(gl::GL_TEXTURE_2D, gl::GL_TEXTURE_MIN_FILTER, static_cast<gl::GLint>(gl::GL_LINEAR));
    gl::glTexParameteri(gl::GL_TEXTURE_2D, gl::GL_TEXTURE_MAG_FILTER, static_cast<gl::GLint>(gl::GL_LINEAR));
    gl::glTexParameteri(gl::GL_TEXTURE_2D, gl::GL_TEXTURE_WRAP_S, static_cast<gl::GLint>(gl::GL_CLAMP_TO_EDGE));
    gl::glTexParameteri(gl::GL_TEXTURE_2D, gl::GL_TEXTURE_WRAP_T, static_cast<gl::GLint>(gl::GL_CLAMP_TO_EDGE));
    gl::glBindFramebuffer(gl::GL_FRAMEBUFFER, resolveFramebuffer_);
    gl::glFramebufferTexture2D(gl::GL_FRAMEBUFFER, gl::GL_COLOR_ATTACHMENT0, gl::GL_TEXTURE_2D, texture_, 0);
    gl::glDrawBuffer(gl::GL_COLOR_ATTACHMENT0);
    gl::glReadBuffer(gl::GL_COLOR_ATTACHMENT0);
    const bool resolveComplete = gl::glCheckFramebufferStatus(gl::GL_FRAMEBUFFER) == gl::GL_FRAMEBUFFER_COMPLETE;

    gl::glBindFramebuffer(gl::GL_FRAMEBUFFER, 0);
    gl::glBindRenderbuffer(gl::GL_RENDERBUFFER, 0);
    gl::glBindTexture(gl::GL_TEXTURE_2D, 0);
    ready_ = renderComplete && resolveComplete;

    if (!ready_)
    {
        std::cerr << "Scene viewport framebuffer is incomplete\n";
    }

    return ready_;
}

// just binds the render target
// renderer::drawviweport does the setting viewport & clearing buffer
void ViewportTarget::begin() const
{
    gl::glBindFramebuffer(gl::GL_FRAMEBUFFER, renderFramebuffer_);
}

// resolve msaa
void ViewportTarget::resolve() const
{
    gl::glDisable(gl::GL_SCISSOR_TEST);
    // bind multisampled fb for reading
    gl::glBindFramebuffer(gl::GL_READ_FRAMEBUFFER, renderFramebuffer_);
    // singlesampled fb for draw
    gl::glBindFramebuffer(gl::GL_DRAW_FRAMEBUFFER, resolveFramebuffer_);
    // copy color samples over matching rectangles
    gl::glBlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_, gl::GL_COLOR_BUFFER_BIT, gl::GL_NEAREST);
    gl::glBindFramebuffer(gl::GL_FRAMEBUFFER, 0);
}

// delete each allocated resource & zero ids and dimensions
void ViewportTarget::shutdown()
{
    if (texture_)
    {
        gl::glDeleteTextures(1, &texture_);
    }

    if (colorBuffer_)
    {
        gl::glDeleteRenderbuffers(1, &colorBuffer_);
    }

    if (depthStencilBuffer_)
    {
        gl::glDeleteRenderbuffers(1, &depthStencilBuffer_);
    }

    if (renderFramebuffer_)
    {
        gl::glDeleteFramebuffers(1, &renderFramebuffer_);
    }

    if (resolveFramebuffer_)
    {
        gl::glDeleteFramebuffers(1, &resolveFramebuffer_);
    }

    texture_ = colorBuffer_ = depthStencilBuffer_ = renderFramebuffer_ = resolveFramebuffer_ = 0;
    width_ = height_ = 0;
    ready_ = false;
}
