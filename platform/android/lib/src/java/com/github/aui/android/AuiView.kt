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
import android.graphics.Rect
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
        private external fun replaceDraft(previous: String, text: String)

        @JvmStatic
        private external fun handleKey(keyCode: Int, codePoint: Int, down: Boolean, repeat: Boolean): Boolean

        @JvmStatic
        private external fun handlePointerButtonDown(x: Float, y: Float, pointerId: Int)

        @JvmStatic
        private external fun handlePointerButtonUp(x: Float, y: Float, pointerId: Int)

        @JvmStatic
        private external fun cancelPointerInput()

        @JvmStatic
        private external fun handlePointerMove(x: Float, y: Float, pointerId: Int)

        @JvmStatic
        private external fun handleInit(internalStoragePath: String)

        @JvmStatic
        private external fun handleRedraw()

        @JvmStatic
        private external fun handleResize(width: Int, height: Int)

        @JvmStatic
        private external fun handleLongPress(x: Float, y: Float)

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
                handleLongPress(event.x, event.y)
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

    private val editorBounds = Rect()
    private var connection: EditorConnection? = null

    override fun getFocusedRect(rect: Rect) {
        if (editorBounds.isEmpty) super.getFocusedRect(rect) else rect.set(editorBounds)
    }

    fun showKeyboard(type: Int, action: Int, top: Int, bottom: Int) {
        connection = null
        editorBounds.set(0, top, width, bottom)
        editorType = type
        editorAction = action
        requestFocus()
        val manager = context.getSystemService(InputMethodManager::class.java)
        manager.restartInput(this)
        manager.showSoftInput(this, InputMethodManager.SHOW_IMPLICIT)
        if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.R) {
            requestApplyInsets()
        } else {
            requestRectangleOnScreen(Rect(editorBounds))
        }
    }

    fun hideKeyboard() {
        connection = null
        editorBounds.setEmpty()
        translationY = 0f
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
        return EditorConnection().also { connection = it }
    }

    // The IME owns a transient composing word. Keep the rest of the text and the selection in AUI.
    private inner class EditorConnection : BaseInputConnection(this@AuiView, true) {
        override fun setComposingText(text: CharSequence, newCursorPosition: Int): Boolean {
            if (connection !== this) return false
            val previous = editable?.toString().orEmpty()
            if (!super.setComposingText(text, newCursorPosition)) return false
            replaceDraft(previous, text.toString())
            return true
        }

        override fun commitText(text: CharSequence, newCursorPosition: Int): Boolean {
            if (connection !== this) return false
            val previous = editable?.toString().orEmpty()
            if (previous != text.toString()) replaceDraft(previous, text.toString())
            return finishComposingText()
        }

        override fun finishComposingText(): Boolean {
            editable?.clear()
            return super.finishComposingText()
        }

        private fun stroke(code: Int): Boolean {
            handleKey(code, 0, true, false)
            return handleKey(code, 0, false, false)
        }

        override fun deleteSurroundingText(beforeLength: Int, afterLength: Int): Boolean {
            if (connection !== this) return false
            finishComposingText()
            return when {
                beforeLength == 1 && afterLength == 0 -> stroke(KeyEvent.KEYCODE_DEL)
                beforeLength == 0 && afterLength == 1 -> stroke(KeyEvent.KEYCODE_FORWARD_DEL)
                else -> false
            }
        }

        override fun performEditorAction(actionCode: Int): Boolean {
            if (connection !== this) return false
            finishComposingText()
            return when (actionCode) {
                EditorInfo.IME_ACTION_DONE -> {
                    hideKeyboard()
                    true
                }
                EditorInfo.IME_ACTION_NEXT -> stroke(KeyEvent.KEYCODE_TAB)
                else -> super.performEditorAction(actionCode)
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
            // Android sees one surface for the whole window. Move it only as far as the focused editor needs.
            val keyboard = insets.getInsets(WindowInsets.Type.ime()).bottom
            val gap = (8 * resources.displayMetrics.density).toInt()
            translationY = if (keyboard > 0 && !editorBounds.isEmpty) {
                (height - keyboard - editorBounds.bottom - gap).coerceIn(-keyboard, 0).toFloat()
            } else {
                0f
            }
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
        if (event.actionMasked == MotionEvent.ACTION_DOWN) connection?.finishComposingText()
        val index = event.actionIndex
        when (event.action and MotionEvent.ACTION_MASK) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> handlePointerButtonDown(event.getX(index), event.getY(index), event.getPointerId(index))
            MotionEvent.ACTION_CANCEL -> cancelPointerInput()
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
