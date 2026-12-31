#include <stdio.h>
#include <stdbool.h>
#include <math.h>

#include "application.h"
#include "texture.h"
#include "peripheral/pts_handler.h"

static float dummySampleSource(void *userdata) {
    // Fake returning an audio sample (silence)
    return 0.0f; 
}

static bool initAudio(Application *app) {
    // Initialize audio system (20MHz CPU, 48kHz audio, 25.175MHz video)
    if (!audioInit(&app->audio, app->cpuFreq, app->sampleFreq, app->videoFreq,
                   app->mainTicker, app->mainTickerUserdata, 
                   vgaTicker, app->vga, 
                   dummySampleSource, app, 
                   &app->sharedState)) {
        SDL_Log("Failed to initialize audio timing engine.");
        return false;
    }
    // Start the audio thread pumping!
    SDL_ResumeAudioStreamDevice(app->audio.stream);    
    return true;
}

static void initVideo(Application *app) {
    vgaInit(app->vga, &app->sharedState);
    SDL_SetAtomicPointer(&app->sharedState.readyFramePtr, NULL);

    // Create a streaming texture matching our emulator's internal resolution
    app->emuTexture = SDL_CreateTexture(app->renderer,
        SDL_PIXELFORMAT_RGBA8888,
        SDL_TEXTUREACCESS_STREAMING,
        vgaGetWidth(app->vga),
        vgaGetHeight(app->vga));
    SDL_SetTextureScaleMode(app->emuTexture, SDL_SCALEMODE_PIXELART);        
}

static void stoppedMode(Application *app) {
    app->is_stepping = true;
    // 1. Request pause
    SDL_SetAtomicInt(&app->sharedState.runRequested, 0);

    // 2. Spinlock wait for audio thread to acknowledge and back off
    while (SDL_GetAtomicInt(&app->sharedState.audioIsBusy) == 1) {
        SDL_Delay(1);
    }
    SDL_Log("Emulator PAUSED. Audio thread safely locked out.");
}

static void runningMode(Application *app) {
    app->is_stepping = false;
    // 1. Reset accumulators so the math doesn't freak out and fast-forward!
    app->audio.audioFractionalAcc = 0;
    app->audio.cpuCycleDebt = 0;
    app->audio.videoFractionalAcc = 0;

    // 2. Resume audio-driven execution
    SDL_SetAtomicInt(&app->sharedState.runRequested, 1);
    SDL_Log("Emulator RESUMED. Audio thread in control.");
}

static void setShowTerminal(Application *app, bool show) {
    app->showTerminal = show;
    if (show) {
        SDL_StartTextInput(app->window);
    } else {
        SDL_StopTextInput(app->window);
    }
}

static void reset(Application *app) {
    app->resetFunc(app->resetUserdata);
    audioReset(&app->audio);
}

bool appInit(Application *app, Cpu *cpu, Vga *vga, MainTicker mainTicker, void *mainTickerUserdata, ResetFunc resetFunc,
    void *resetUserdata, int cpuFreq, int videoFreq, int sampleFreq, BooleanFunc ledFunc, void *ledFuncUserdata,
    SnesPad *snesPad) {
    memset(app, 0, sizeof(Application));
    app->cpu = cpu;
    app->vga = vga;
    app->mainTicker = mainTicker;
    app->mainTickerUserdata = mainTickerUserdata;
    app->resetFunc = resetFunc;
    app->resetUserdata = resetUserdata;
    app->cpuFreq = cpuFreq;
    app->videoFreq = videoFreq;
    app->sampleFreq = sampleFreq;
    app->ledFunc = ledFunc;
    app->ledFuncUserdata = ledFuncUserdata;
    app->snesPad = snesPad;

    app->width = 640;
    app->height = 480;
    // The user normally types in a terminal, so the emulator window is in the background
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_EVENTS|SDL_INIT_GAMEPAD)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }

    // Get desktop display mode to calculate 3/4 size
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
    int w = (mode->w * 2) / 3;
    int h = (mode->h * 2) / 3;

    Uint32 window_flags = SDL_WINDOW_RESIZABLE;

    if (!(app->window = SDL_CreateWindow("emuse", w, h, window_flags))) {
        return false;
    }

    if (!(app->renderer = SDL_CreateRenderer(app->window, NULL))) {
        return false;
    }

    if (!(app->target = textureCreate(app->renderer, app->width, app->height))) {
        return false;
    }
    SDL_SetTextureScaleMode(app->target, SDL_SCALEMODE_PIXELART);    

    fontInit(&app->font, app->renderer);

    if (!terminalInit(&app->terminal, PTS_SYMLINK_NAME, fontGlyphData())) {
        return false;
    }
    setShowTerminal(app, true);

    // --- Init Emulator Sync State ---
    SDL_SetAtomicInt(&app->sharedState.runRequested, 1);
    SDL_SetAtomicInt(&app->sharedState.audioIsBusy, 0);

    initVideo(app);

    if (!initAudio(app)) {
        return false;
    }

    emuStatsInit(&app->stats, SDL_GetTicksNS());

    debuggerInit(&app->debugger, cpu->disassemblyFunc, cpu->cpuStateFunc, cpu->probeUserdata, app->renderer, &app->font, 
        320, 3*vgaGetHeight(app->vga)/2);

    reset(app);
    app->running = true;
    app->is_fullscreen = false;    
    app->showHardware = true;
    stoppedMode(app);
    return true;
}

void appDestroy(Application *app) {
    audioDestroy(&app->audio); // Clean up the audio stream!
    if (app->gamepad != NULL) {
        SDL_CloseGamepad(app->gamepad);
    }
    terminalDestroy(&app->terminal);
    fontDestroy(&app->font);
    SDL_DestroyTexture(app->target);
    SDL_DestroyRenderer(app->renderer);
    SDL_DestroyWindow(app->window);
    SDL_Quit();
}

// Connect the built-in terminal to the pseudo terminal, or release it for e.g. picocom
void appSetTerminalAttached(Application *app, bool attached) {
    if (attached) {
        terminalAttach(&app->terminal);
    } else {
        terminalDetach(&app->terminal);
    }
}

// Show the built-in terminal, or the VGA screen (toggled with F12)
void appSetShowTerminal(Application *app, bool show) {
    setShowTerminal(app, show);
}

void appSetUploadFile(Application *app, const char *path) {
    app->uploadFile = path;
}

void appSetUart(Application *app, Uart *uart) {
    app->uart = uart;
}

static void setStatusMessage(Application *app, const char *message) {
    snprintf(app->statusMessage, sizeof(app->statusMessage), "%s", message);
    app->statusUntil = SDL_GetTicks() + 3000;
}

static const char *uploadFileName(Application *app) {
    const char *slash = strrchr(app->uploadFile, '/');
    return slash ? slash + 1 : app->uploadFile;
}

static void toggleUpload(Application *app) {
    char message[81];
    if (terminalIsUploading(&app->terminal)) {
        terminalCancelUpload(&app->terminal);
        setStatusMessage(app, "UPLOAD CANCELLED");
    } else if (app->uploadFile == NULL) {
        setStatusMessage(app, "NO UPLOAD FILE, START WITH -u <file>");
    } else if (!terminalIsAttached(&app->terminal)) {
        setStatusMessage(app, "TERMINAL DETACHED, CANNOT UPLOAD");
    } else if (!terminalStartUpload(&app->terminal, app->uploadFile)) {
        snprintf(message, sizeof(message), "FAILED TO READ %s", uploadFileName(app));
        setStatusMessage(app, message);
    }
}

// Leave the initial paused state and start executing
void appResume(Application *app) {
    if (app->is_stepping && !app->cpu->crashed) {
        runningMode(app);
    }
}

static void toggleStepping(Application *app) {
    if (!app->is_stepping) {
        stoppedMode(app);
    } else if (!app->cpu->crashed) {
        runningMode(app);
    }
}

static void singleStep(Application *app) {
    // Because audioIsBusy == 0, we have 100% exclusive access to the system.
    if (app->cpu->crashed) {
        return;
    }
    int cycles = app->audio.mainTicker(app->audio.mainTickerUserdata);
    if (cycles <= 0) {
        return;
    }

    // Catch up the video manually for this single instruction
    app->audio.videoFractionalAcc += (int64_t)cycles * app->audio.videoFreq;
    int videoTicks = app->audio.videoFractionalAcc / app->audio.cpuFreq;
    app->audio.videoFractionalAcc %= app->audio.cpuFreq;

    if (videoTicks > 0) {
        app->audio.videoTicker(app->audio.videoTickerUserdata, videoTicks);
    }

    SDL_Log("Single-stepped %d CPU cycles. Video ticked %d times.", cycles, videoTicks);
}

// Map by position: SDL south/east/west/north = SNES B/A/Y/X
static uint16_t gamepadButtonToSnes(Uint8 button) {
    switch (button) {
        case SDL_GAMEPAD_BUTTON_SOUTH:          return SNES_BUTTON_B;
        case SDL_GAMEPAD_BUTTON_EAST:           return SNES_BUTTON_A;
        case SDL_GAMEPAD_BUTTON_WEST:           return SNES_BUTTON_Y;
        case SDL_GAMEPAD_BUTTON_NORTH:          return SNES_BUTTON_X;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:  return SNES_BUTTON_L;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return SNES_BUTTON_R;
        case SDL_GAMEPAD_BUTTON_BACK:           return SNES_BUTTON_SELECT;
        case SDL_GAMEPAD_BUTTON_START:          return SNES_BUTTON_START;
        case SDL_GAMEPAD_BUTTON_DPAD_UP:        return SNES_BUTTON_UP;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:      return SNES_BUTTON_DOWN;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:      return SNES_BUTTON_LEFT;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:     return SNES_BUTTON_RIGHT;
        default:                                return 0;
    }
}

static void setSnesButtons(Application *app, uint16_t buttons) {
    app->snesButtons = buttons;
    snesPadSetButtons(app->snesPad, buttons);
}

static void handleGamepadEvent(Application *app, SDL_Event *event) {
    if (event->type == SDL_EVENT_GAMEPAD_ADDED) {
        if (app->gamepad == NULL) {
            app->gamepad = SDL_OpenGamepad(event->gdevice.which);
            if (app->gamepad != NULL) {
                SDL_Log("Gamepad connected: %s", SDL_GetGamepadName(app->gamepad));
            }
        }
        return;
    }
    if (app->gamepad == NULL || event->gdevice.which != SDL_GetGamepadID(app->gamepad)) {
        return;
    }
    if (event->type == SDL_EVENT_GAMEPAD_REMOVED) {
        SDL_Log("Gamepad disconnected");
        SDL_CloseGamepad(app->gamepad);
        app->gamepad = NULL;
        setSnesButtons(app, 0);
    } else if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        setSnesButtons(app, app->snesButtons | gamepadButtonToSnes(event->gbutton.button));
    } else if (event->type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        setSnesButtons(app, app->snesButtons & ~gamepadButtonToSnes(event->gbutton.button));
    }
}

static void handleEvents(Application* app) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            app->running = false;
        }
        else if (event.type == SDL_EVENT_TEXT_INPUT) {
            if (app->showTerminal && !(SDL_GetModState() & SDL_KMOD_LALT)) {
                terminalTextInput(&app->terminal, event.text.text);
            }
        }
        else if (event.type == SDL_EVENT_GAMEPAD_ADDED || event.type == SDL_EVENT_GAMEPAD_REMOVED ||
                 event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
            handleGamepadEvent(app, &event);
        }
        else if (event.type == SDL_EVENT_KEY_DOWN) {
            SDL_Keycode key = event.key.key;
            SDL_Keymod mod = event.key.mod;

            // Alt + Enter or F11: Toggle Fullscreen
            if (((mod & SDL_KMOD_ALT) && key == SDLK_RETURN) || key == SDLK_F11) {
                app->is_fullscreen = !app->is_fullscreen;
                SDL_SetWindowFullscreen(app->window, app->is_fullscreen);
            }

            // Alt + Q: Quit
            if ((mod & SDL_KMOD_ALT) && key == SDLK_Q) {
                app->running = false;
            }

            if (key == SDLK_F8) {
                toggleStepping(app);
            }
            if (key == SDLK_F1) {
                app->showSpeed = !app->showSpeed;
            }
            if (key == SDLK_F2) {
                app->showHardware = !app->showHardware;
            }
            if (key == SDLK_F3) {
                app->pixelPerfect = !app->pixelPerfect;
            }
            if (key == SDLK_F12) {
                setShowTerminal(app, !app->showTerminal);
            }            
            // --- Single Step Execution ---
            if (((key == SDLK_F5) || (key == SDLK_F6)) && app->is_stepping) {
                singleStep(app);
            }
            // Ctrl+Shift, since plain Ctrl+letter belongs to the terminal
            if ((mod & SDL_KMOD_CTRL) && (mod & SDL_KMOD_SHIFT)) {
                if (key == SDLK_R) {
                    reset(app);
                }
                if (key == SDLK_D) {
                    appSetTerminalAttached(app, !terminalIsAttached(&app->terminal));
                }
                if (key == SDLK_U) {
                    toggleUpload(app);
                }
                if (key == SDLK_M) {
                    app->showMemory = !app->showMemory;
                    debuggerSetShowMemory(&app->debugger, app->showMemory);
                }
            }
            // Keys that do not produce text input (Enter, arrows, Ctrl+letter, ...)
            if (app->showTerminal) {
                terminalKeyDown(&app->terminal, key, mod);
            }
        }
    }
}

static void renderEmulatorOutput(Application *app) {
    // In application.c -> render()

    // --- 1. Atomically grab the finished frame AND clear the slot to NULL ---
    uint32_t *readyFrame = (uint32_t *)SDL_SetAtomicPointer((void **)&app->sharedState.readyFramePtr, NULL);

    if (app->showTerminal) {
        // Show the built-in terminal instead of the VGA output
        bool cursorOn = terminalCursorBlinkOn(&app->terminal);
        SDL_UpdateTexture(app->emuTexture, NULL, terminalRender(&app->terminal, cursorOn), TERMINAL_WIDTH * sizeof(uint32_t));
    } else if (readyFrame != NULL) {
        // 2. Upload the pixels to our emulator texture
        SDL_UpdateTexture(app->emuTexture, NULL, readyFrame, vgaGetWidth(app->vga) * sizeof(uint32_t));
    } else if (app->is_stepping) {
        // Because the audio thread is locked out, it is 100% safe to read 
        // the active PPU memory mid-draw!
        SDL_UpdateTexture(app->emuTexture, NULL, app->vga->activeWriteBuffer, vgaGetWidth(app->vga) * sizeof(uint32_t));
    }

    // --- 3. Draw the emulator texture to the screen ---
    SDL_FRect destRect = {0, 0, vgaGetWidth(app->vga), vgaGetHeight(app->vga)};
    SDL_RenderTexture(app->renderer, app->emuTexture, NULL, &destRect);
}


static float calculateScale(int sourceW, int sourceH,
                            int targetW, int targetH,
                            bool pixelPerfect) {
    float scaleX = (float)targetW / sourceW;
    float scaleY = (float)targetH / sourceH;
    float scale = (scaleX < scaleY) ? scaleX : scaleY;

    if (pixelPerfect) {
        scale = floorf(scale);
        if (scale < 1.0f) {
            scale = 1.0f;
        }
    }

    return scale;
}

static void renderTargetTexture(Application *app) {
    SDL_SetRenderTarget(app->renderer, NULL);
    SDL_SetRenderDrawColor(app->renderer, 6, 6, 6, 255);
    SDL_RenderClear(app->renderer);

    // 3. Get the current size of the window/renderer
    int winW, winH;
    SDL_GetRenderOutputSize(app->renderer, &winW, &winH);

    float scale = calculateScale(app->width, app->height, winW, winH, app->pixelPerfect);
    // 4. Calculate the scaling factor
    //float scaleX = (float)winW / app->width;
    //float scaleY = (float)winH / app->height;

    // Use the smaller scale to ensure the image fits entirely inside the window
    //float scale = (scaleX < scaleY) ? scaleX : scaleY;

    // 5. Calculate the final dimensions and center position
    SDL_FRect destRect;
    destRect.w = app->width * scale;
    destRect.h = app->height * scale;
    if (app->is_stepping) {
        destRect.x = winW - destRect.w;
    } else {
        destRect.x = (int)((winW - destRect.w) / 2.0f);  // Center horizontally
    }
    destRect.y = (int)((winH - destRect.h) / 2.0f);  // Center vertically

    // 6. Draw the target texture into the calculated bounding box
    SDL_RenderTexture(app->renderer, app->target, NULL, &destRect);
}

static void renderHardware(Application *app, int y, int height) {
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(app->renderer, 0, 0, 0, 160);
    SDL_FRect rect = {.x = 0, .y = y, .w = vgaGetWidth(app->vga), .h = height};
    SDL_RenderFillRect(app->renderer, &rect);
    const int ledWidth = 24;
    const int ledHeight = height-2;
    rect.x = vgaGetWidth(app->vga) - ledWidth - 1;
    rect.y = y+1;
    rect.w = ledWidth;
    rect.h = ledHeight;
    if (app->ledFunc(app->ledFuncUserdata)) {
        SDL_SetRenderDrawColor(app->renderer, 13,255,13,255);
    } else {
        SDL_SetRenderDrawColor(app->renderer, 03,77,03,255);
    }
    SDL_RenderFillRect(app->renderer, &rect);

}

static void renderFps(Application *app, int y, int height) {
    emuStatsUpdate(&app->stats, app->audio.totalCyclesRun, SDL_GetTicksNS(), vgaGetFrameCount(app->vga));
    char buf[80];
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(app->renderer, 0, 0, 0, 160);
    SDL_FRect rect = {.x = 0, .y = y, .w = vgaGetWidth(app->vga), .h = height};
    SDL_RenderFillRect(app->renderer, &rect);
    snprintf(buf,
        sizeof(buf),
        "[F8] Debugger | [F11] Fullscreen | FPS: %2.1f (%7.1f) | CPU: %.2f MHz",
        emuStatsCurrentFps(&app->stats),
        emuStatsRenderFps(&app->stats),
        emuStatsCurrentMhz(&app->stats));
    fontWrite(&app->font, buf, 2, y + 1, 0xFFFFFFDF);
}

static void renderBannerLine(Application *app, int y, char *text) {
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(app->renderer, 0, 0, 0, 200);
    SDL_FRect rect = {.x = 0, .y = y, .w = app->width, .h = 18};
    SDL_RenderFillRect(app->renderer, &rect);
    fontWrite(&app->font, text, 2, y + 1, 0xFFFF55FF);
}

static void renderTerminalBanner(Application *app, char *text) {
    renderBannerLine(app, 0, text);
}

/* What goes over the pts while an outside program (picocom, a test) uses it */
static void renderUartCounters(Application *app) {
    char text[81];
    snprintf(text, sizeof(text), "SENT: %u  RECEIVED: %u",
        uartBytesSent(app->uart), uartBytesReceived(app->uart));
    renderBannerLine(app, 18, text);
}

static void renderTerminalStatus(Application *app) {
    char text[81];
    if (terminalIsUploading(&app->terminal)) {
        snprintf(text, sizeof(text), "UPLOADING %s %d%% (CTRL+SHIFT+U CANCELS)",
            uploadFileName(app), terminalUploadProgress(&app->terminal));
        renderTerminalBanner(app, text);
    } else if (SDL_GetTicks() < app->statusUntil) {
        renderTerminalBanner(app, app->statusMessage);
    } else if (app->showTerminal && !terminalIsAttached(&app->terminal)) {
        renderTerminalBanner(app, "TERMINAL DETACHED, PRESS [CTRL+SHIFT+D] TO ATTACH");
        if (app->uart != NULL) {
            renderUartCounters(app);
        }
    }
}

static void renderCrashed(Application *app) {
    fontWrite(&app->font, "UNIMPLEMENTED INSTRUCTION, PRESS [CTRL+SHIFT+R] TO RESET", 0, app->height/2,0xff0000ff);
}

static void render(Application* app) {
    bool showDebug = app->is_stepping;
    if (showDebug) {
        debuggerUpdate(&app->debugger);
    }

    SDL_SetRenderTarget(app->renderer, app->target);    
    // Clear to Black
    SDL_SetRenderDrawColor(app->renderer, 0,0,0, 255);
    SDL_RenderClear(app->renderer);    

    renderEmulatorOutput(app);

    int height = 18;
    int y = vgaGetHeight(app->vga) - height;

    if (!app->is_stepping && app->showSpeed) {
        renderFps(app, y, height);
        y = y - height;
    }
    if (app->showHardware) {
        renderHardware(app, y, height);
    }
    if (app->cpu->crashed) {
        renderCrashed(app);
    }
    renderTerminalStatus(app);
    renderTargetTexture(app);

    if (showDebug) {
        int winW, winH;
        SDL_GetRenderOutputSize(app->renderer, &winW, &winH);

        // 4. Calculate the scaling factor
        float scaleX = (float)winW / debuggerWidth(&app->debugger);
        float scaleY = (float)winH / debuggerHeight(&app->debugger);
        float scale = (scaleX < scaleY) ? scaleX : scaleY;

        SDL_FRect destRect = {0, 0, scale * debuggerWidth(&app->debugger), scale * debuggerHeight(&app->debugger)};
        SDL_SetTextureScaleMode(debuggerTexture(&app->debugger), SDL_SCALEMODE_PIXELART);
        SDL_RenderTexture(app->renderer, debuggerTexture(&app->debugger), NULL, &destRect);
    }    
    // Swap buffers
    SDL_RenderPresent(app->renderer);
}

// Drawing is what takes CPU time, so not in every round. But at once when the
// terminal has new output: waiting for the next frame (or for VSync, which also
// holds up the keys) makes typing feel slow
#define FRAME_TIME_NS           (SDL_NS_PER_SECOND / 60)
#define TERMINAL_FRAME_TIME_NS  (5 * SDL_NS_PER_MS)     // At most this often while it prints a lot
#define MAX_WAIT_MS             2                       // Then look for output from the terminal

void appRun(Application *app) {
    uint64_t lastRender = 0;
    bool terminalChanged = false;

    while (app->running) {
        if (app->cpu->crashed && !app->is_stepping) {
            stoppedMode(app);
        }
        handleEvents(app);        
        if (terminalUpdate(&app->terminal)) {
            terminalChanged = true;
        }
        
        // This is where you will eventually call your 68k execution step
        
        uint64_t elapsed = SDL_GetTicksNS() - lastRender;
        if ((elapsed >= FRAME_TIME_NS) || (terminalChanged && (elapsed >= TERMINAL_FRAME_TIME_NS))) {
            lastRender += elapsed;
            terminalChanged = false;
            render(app);
        }
        SDL_WaitEventTimeout(NULL, MAX_WAIT_MS);    // Leaves the event for handleEvents
    }
}
