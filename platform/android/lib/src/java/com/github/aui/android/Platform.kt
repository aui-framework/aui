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

import android.app.Activity
import android.app.UiModeManager
import android.content.ComponentCallbacks
import android.content.Intent
import android.content.res.Configuration
import android.os.Build
import android.net.Uri
import android.text.InputType
import android.view.inputmethod.EditorInfo
import androidx.appcompat.app.AlertDialog

object Platform {
    @JvmField
    var ourContext: Activity? = null

    @JvmStatic
    private external fun appearanceChanged(dark: Boolean, contrast: Float)

    @JvmStatic
    fun observeAppearance() {
        val app = ourContext?.applicationContext ?: return
        val manager = app.getSystemService(UiModeManager::class.java)
        fun publish(config: Configuration) {
            val dark = (config.uiMode and Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES
            val contrast = if (Build.VERSION.SDK_INT >= 34) manager?.contrast ?: 0f else 0f
            appearanceChanged(dark, contrast)
        }
        app.registerComponentCallbacks(object : ComponentCallbacks {
            override fun onConfigurationChanged(config: Configuration) = publish(config)
            override fun onLowMemory() {}
        })
        if (Build.VERSION.SDK_INT >= 34) {
            manager?.addContrastChangeListener(app.mainExecutor) { publish(app.resources.configuration) }
        }
        publish(app.resources.configuration)
    }

    @JvmStatic
    fun showMessageBox(title: String, message: String, dark: Boolean) {
        ourContext?.runOnUiThread {
            val theme = if (dark) androidx.appcompat.R.style.Theme_AppCompat_Dialog_Alert
                        else androidx.appcompat.R.style.Theme_AppCompat_Light_Dialog_Alert
            AlertDialog.Builder(ourContext!!, theme).setMessage(message).setTitle(title)
                .setPositiveButton("Ok") { dialog, which -> }.show()
        }
    }

    @JvmStatic
    private fun requestRedraw() {
        AuiView.ourCurrentSurface?.requestRender()
    }


    @JvmStatic
    fun copyToClipboard(text: String) {
    }

    @JvmStatic
    private fun showKeyboard(iKeyboardType: Int, iKeyboardAction: Int, isPassword: Boolean, top: Int, bottom: Int) {
        var keyboardType = when (iKeyboardType) {
            /* EMAIL */ 1 -> InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS
            /* MULTILINE */ 2 -> InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_MULTI_LINE
            /* NUMBER */ 3 -> InputType.TYPE_CLASS_NUMBER
            /* URL */ 4 -> InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
            /* default */ else -> InputType.TYPE_CLASS_TEXT
        }
        if (isPassword) {
            keyboardType = if (iKeyboardType == 3) {
                InputType.TYPE_CLASS_NUMBER or InputType.TYPE_NUMBER_VARIATION_PASSWORD
            } else {
                InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
            }
        }

        val keyboardAction = when (iKeyboardAction) {
            /* DONE */ 1 -> EditorInfo.IME_ACTION_DONE
            /* GO */ 2 -> EditorInfo.IME_ACTION_GO
            /* SEND */ 3 -> EditorInfo.IME_ACTION_SEND
            /* SEARCH */ 4 -> EditorInfo.IME_ACTION_SEARCH
            /* NEXT */ 5 -> EditorInfo.IME_ACTION_NEXT
            /* default */ else -> EditorInfo.IME_ACTION_UNSPECIFIED
        }
        ourContext?.runOnUiThread {
            AuiView.ourCurrentSurface?.showKeyboard(keyboardType, keyboardAction, top, bottom)
        }
    }

    @JvmStatic
    private fun hideKeyboard() {
        ourContext?.runOnUiThread {
            AuiView.ourCurrentSurface?.hideKeyboard()
        }
    }

    @JvmStatic
    private fun openUrl(url: String) {
        val intent = Intent(Intent.ACTION_VIEW, Uri.parse(url))
        AuiView.ourCurrentSurface?.context?.startActivity(intent)
    }

    @JvmStatic
    fun getDpiRatio(): Float = ourContext?.resources?.displayMetrics?.density ?: 2.0f
}