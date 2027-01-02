#include "Input.h"
#include "Audio/Audio.h"
#include "Config.h"
#include "Game.h"
#include "Localisation/StringIds.h"
#include "Ui.h"
#include "Ui/ScrollView.h"
#include "Ui/Window.h"
#include <SDL3/SDL.h>
#include <map>

namespace OpenLoco::Input
{
    static Flags _flags;
    static State _state;
    static Ui::Point _cursorDragStart;
    static uint32_t _cursorDragState;
    static bool _cursorDragRelative;
    static float _cursorDragRemainderX;
    static float _cursorDragRemainderY;
    static bool _exitRequested = false;

    void init()
    {
        _flags = Flags::none;
        _state = State::reset;
    }

    bool hasFlag(Flags value)
    {
        return (_flags & value) != Flags::none;
    }

    void setFlag(Flags value)
    {
        _flags |= value;
    }

    void resetFlag(Flags value)
    {
        _flags &= ~value;
    }

    State state()
    {
        return _state;
    }

    void state(State state)
    {
        _state = state;
    }

    // 0x00407218
    void startCursorDrag()
    {
        if (_cursorDragState == 0)
        {
            _cursorDragState = 1;
            auto cursor = Ui::getCursorPos();
            _cursorDragStart = cursor;
            _cursorDragRemainderX = 0.0f;
            _cursorDragRemainderY = 0.0f;

            _cursorDragRelative = Ui::setRelativeMouseMode(true);
            if (_cursorDragRelative)
            {
                SDL_GetRelativeMouseState(nullptr, nullptr);
            }
            else
            {
                Ui::hideCursor();
            }
        }
    }

    // 0x00407231
    void stopCursorDrag()
    {
        if (_cursorDragState != 0)
        {
            _cursorDragState = 0;
            if (_cursorDragRelative)
            {
                Ui::setRelativeMouseMode(false);
                _cursorDragRelative = false;
            }
            Ui::setCursorPos(_cursorDragStart.x, _cursorDragStart.y);
            Ui::showCursor();
        }
    }

    Ui::Point getNextDragOffset()
    {
        float deltaX = 0.0f;
        float deltaY = 0.0f;

        if (_cursorDragRelative)
        {
            SDL_GetRelativeMouseState(&deltaX, &deltaY);
        }
        else
        {
            const auto current = Ui::getCursorPos();
            deltaX = static_cast<float>(current.x - _cursorDragStart.x);
            deltaY = static_cast<float>(current.y - _cursorDragStart.y);

            Ui::setCursorPos(_cursorDragStart.x, _cursorDragStart.y);
        }

        const auto scale = Config::get().scaleFactor;
        _cursorDragRemainderX += deltaX / scale;
        _cursorDragRemainderY += deltaY / scale;

        const auto offsetX = static_cast<int16_t>(_cursorDragRemainderX);
        const auto offsetY = static_cast<int16_t>(_cursorDragRemainderY);
        _cursorDragRemainderX -= offsetX;
        _cursorDragRemainderY -= offsetY;

        return { offsetX, offsetY };
    }

    // 0x004072EC
    bool processMessagesMini()
    {
        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            switch (e.type)
            {
                case SDL_EVENT_QUIT:
                    return false;
                case SDL_EVENT_WINDOW_MOVED:
                    Ui::windowPositionChanged(e.window.data1, e.window.data2);
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    Ui::triggerResize();
                    break;
            }
        }
        return false;
    }

    // 0x0040726D
    bool processMessages()
    {
        // The game has more than one loop for processing messages, if the secondary loop receives
        // SDL_QUIT then the message would be lost for the primary loop so we have to keep track of it.
        if (_exitRequested)
        {
            return false;
        }

        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            switch (e.type)
            {
                case SDL_EVENT_QUIT:
                    _exitRequested = true;
                    return false;

                case SDL_EVENT_WINDOW_MOVED:
                    Ui::windowPositionChanged(e.window.data1, e.window.data2);
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    Ui::triggerResize();
                    break;

                case SDL_EVENT_MOUSE_MOTION:
                {
                    auto scaleFactor = Config::get().scaleFactor;
                    auto x = static_cast<int32_t>(e.motion.x / scaleFactor);
                    auto y = static_cast<int32_t>(e.motion.y / scaleFactor);
                    auto xrel = static_cast<int32_t>(e.motion.xrel / scaleFactor);
                    auto yrel = static_cast<int32_t>(e.motion.yrel / scaleFactor);
                    moveMouse(x, y, xrel, yrel);
                    break;
                }
                case SDL_EVENT_MOUSE_WHEEL:
                    mouseWheel(e.wheel.integer_y);
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                {
                    auto scaleFactor = Config::get().scaleFactor;
                    const auto x = static_cast<int32_t>(e.button.x / scaleFactor);
                    const auto y = static_cast<int32_t>(e.button.y / scaleFactor);
                    setPendingMouseInputUpdate();
                    switch (e.button.button)
                    {
                        case SDL_BUTTON_LEFT:
                            enqueueMouseButton({ { x, y }, 1 });
                            break;
                        case SDL_BUTTON_RIGHT:
                            enqueueMouseButton({ { x, y }, 2 });
                            setRightMouseButtonDown(true);
                            break;
                    }
                    break;
                }
                case SDL_EVENT_MOUSE_BUTTON_UP:
                {
                    auto scaleFactor = Config::get().scaleFactor;
                    const auto x = static_cast<int32_t>(e.button.x / scaleFactor);
                    const auto y = static_cast<int32_t>(e.button.y / scaleFactor);
                    setPendingMouseInputUpdate();
                    switch (e.button.button)
                    {
                        case SDL_BUTTON_LEFT:
                            enqueueMouseButton({ { x, y }, 3 });
                            break;
                        case SDL_BUTTON_RIGHT:
                            enqueueMouseButton({ { x, y }, 4 });
                            setRightMouseButtonDown(false);
                            break;
                    }
                    break;
                }
                case SDL_EVENT_KEY_DOWN:
                {
                    auto keycode = e.key.key;

#if !(defined(__APPLE__) && defined(__MACH__))
                    // Toggle fullscreen when ALT+RETURN is pressed
                    if (keycode == SDLK_RETURN)
                    {
                        if ((e.key.mod & SDL_KMOD_LALT) || (e.key.mod & SDL_KMOD_RALT))
                        {
                            Ui::toggleFullscreenDesktop();
                        }
                    }
#endif

                    handleKeyInput(keycode);
                    break;
                }
                case SDL_EVENT_KEY_UP:
                    break;
                case SDL_EVENT_TEXT_INPUT:
                    enqueueText(e.text.text);
                    break;

                case SDL_EVENT_DROP_FILE:
                    Game::onDropFile(e.drop.data);
                    break;
            }
        }

        readKeyboardState();
        return true;
    }
}
