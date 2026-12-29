/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors, Magicsea
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
package com.github.aui.android

import android.content.Context
import android.opengl.GLSurfaceView
import android.text.InputType
import android.view.GestureDetector
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.WindowInsets
import android.view.inputmethod.BaseInputConnection
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputMethodManager
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class AuiView(context: Context) : GLSurfaceView(context) {
    private val mGestureDetector: GestureDetector
    private var mRenderer: Renderer? = null

    companion object {
        var ourCurrentSurface: AuiView? = null

        @JvmStatic
        private external fun handleKey(keyCode: Int, codePoint: Int, down: Boolean, repeat: Boolean): Boolean

        @JvmStatic
        private external fun handlePointerButtonDown(x: Float, y: Float, pointerId: Int)

        @JvmStatic
        private external fun handlePointerButtonUp(x: Float, y: Float, pointerId: Int)

        @JvmStatic
        private external fun handlePointerMove(x: Float, y: Float, pointerId: Int)

        @JvmStatic
        private external fun handleInit(internalStoragePath: String)

        @JvmStatic
        private external fun handleRedraw()

        @JvmStatic
        private external fun handleResize(width: Int, height: Int)

        @JvmStatic
        private external fun handleLongPress(width: Int, height: Int)

        @JvmStatic
        private external fun handleSafeAreaInsets(left: Int, top: Int, right: Int, bottom: Int)
    }

    init {
        isFocusableInTouchMode = true
        ourCurrentSurface = this
        mGestureDetector = GestureDetector(context, object : GestureDetector.OnGestureListener {
            override fun onDown(motionEvent: MotionEvent): Boolean {
                return true
            }

            override fun onScroll(
                e1: MotionEvent?,
                e2: MotionEvent,
                distanceX: Float,
                distanceY: Float
            ): Boolean {
                return true
            }

            override fun onShowPress(motionEvent: MotionEvent) {}
            override fun onSingleTapUp(motionEvent: MotionEvent): Boolean {
                return false
            }

            override fun onLongPress(event: MotionEvent) {
                handleLongPress(event.x.toInt(), event.y.toInt())
            }
            override fun onFling(
                start: MotionEvent?,
                current: MotionEvent,
                velX: Float,
                velY: Float
            ): Boolean {
                return false
            }
        })

        setEGLContextClientVersion(2)
        setEGLConfigChooser(8, 8, 8, 8, 16, 8)
        val internalStoragePath = context.filesDir.path
        setRenderer(object : Renderer {
            override fun onSurfaceCreated(gl: GL10, config: EGLConfig) {
                handleInit(internalStoragePath)
            }

            override fun onSurfaceChanged(gl: GL10, width: Int, height: Int) {
                handleResize(width, height)
            }

            override fun onDrawFrame(gl: GL10) {
                handleRedraw()
            }
        }.also { mRenderer = it })
        renderMode = RENDERMODE_CONTINUOUSLY
    }

    private var editorType = InputType.TYPE_NULL
    private var editorAction = EditorInfo.IME_ACTION_UNSPECIFIED

    fun showKeyboard(type: Int, action: Int) {
        editorType = type
        editorAction = action
        requestFocus()
        val manager = context.getSystemService(InputMethodManager::class.java)
        manager.restartInput(this)
        manager.showSoftInput(this, InputMethodManager.SHOW_IMPLICIT)
    }

    fun hideKeyboard() {
        editorType = InputType.TYPE_NULL
        val manager = context.getSystemService(InputMethodManager::class.java)
        manager.hideSoftInputFromWindow(windowToken, 0)
        manager.restartInput(this)
    }

    override fun onCheckIsTextEditor() = editorType != InputType.TYPE_NULL

    override fun onCreateInputConnection(info: EditorInfo): InputConnection? {
        if (!onCheckIsTextEditor()) return null
        info.inputType = editorType
        info.imeOptions = editorAction or EditorInfo.IME_FLAG_NO_EXTRACT_UI
        // AUI owns the text and selection. Android's fallback connection sends committed text as key events.
        return object : BaseInputConnection(this, false) {
            private fun stroke(code: Int) {
                sendKeyEvent(KeyEvent(KeyEvent.ACTION_DOWN, code))
                sendKeyEvent(KeyEvent(KeyEvent.ACTION_UP, code))
            }

            override fun deleteSurroundingText(beforeLength: Int, afterLength: Int): Boolean {
                if (!editable.isNullOrEmpty()) return super.deleteSurroundingText(beforeLength, afterLength)
                if (beforeLength == 1 && afterLength == 0) {
                    stroke(KeyEvent.KEYCODE_DEL)
                    return true
                }
                if (beforeLength == 0 && afterLength == 1) {
                    stroke(KeyEvent.KEYCODE_FORWARD_DEL)
                    return true
                }
                return false
            }

            override fun performEditorAction(actionCode: Int): Boolean {
                if (actionCode == EditorInfo.IME_ACTION_NEXT) {
                    stroke(KeyEvent.KEYCODE_TAB)
                    return true
                }
                return super.performEditorAction(actionCode)
            }
        }
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean =
        handleKey(keyCode, event.unicodeChar, true, event.repeatCount > 0) || super.onKeyDown(keyCode, event)

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean =
        handleKey(keyCode, event.unicodeChar, false, false) || super.onKeyUp(keyCode, event)

    @Suppress("DEPRECATION", "OVERRIDE_DEPRECATION")
    override fun onKeyMultiple(keyCode: Int, repeatCount: Int, event: KeyEvent): Boolean {
        val text = event.characters ?: return super.onKeyMultiple(keyCode, repeatCount, event)
        text.codePoints().forEach { handleKey(KeyEvent.KEYCODE_UNKNOWN, it, true, false) }
        return true
    }

    override fun onApplyWindowInsets(insets: WindowInsets): WindowInsets {
        // system bars and display cutout are the safe area; the keyboard is not.
        if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.R) {
            val i = insets.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout())
            handleSafeAreaInsets(i.left, i.top, i.right, i.bottom)
        } else {
            @Suppress("DEPRECATION")
            handleSafeAreaInsets(
                insets.systemWindowInsetLeft,
                insets.systemWindowInsetTop,
                insets.systemWindowInsetRight,
                // systemWindowInsetBottom includes the keyboard on these versions; stable insets do not.
                insets.stableInsetBottom
            )
        }
        return super.onApplyWindowInsets(insets)
    }

    override fun onTouchEvent(event: MotionEvent?): Boolean {
        if (event == null) {
            return true
        }
        val index = event.actionIndex
        when (event.action and MotionEvent.ACTION_MASK) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> handlePointerButtonDown(event.getX(index), event.getY(index), event.getPointerId(index))
            MotionEvent.ACTION_MOVE -> {
                for (i in 0 until event.pointerCount) {
                    handlePointerMove(event.getX(i), event.getY(i), event.getPointerId(i))
                }
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> handlePointerButtonUp(event.getX(index), event.getY(index), event.getPointerId(index))
        }
        mGestureDetector.onTouchEvent(event)
        return true
    }
}
