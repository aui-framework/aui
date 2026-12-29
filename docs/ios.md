---
icon: simple/ios
---

# iOS (operating system)

iOS is an operating system developed by Apple, designed for their mobile devices such as iPhone, iPad, and iPod touch.
It provides a secure, user-friendly interface to manage apps, files, music, photos, and other content.


!!! bug "Early Access Feature"

    At the moment, support of iOS in AUI Framework is in early stage and lacks a lot of features.

iOS shares its XNU kernel and codebase with [macos].

## Key considerations

- iOS is easier to support than [android] due to limited number of devices and OS versions
- You'd need a [macos] machine to build and run an iOS app
- smartphones come with high density displays, so you need to use density-independent dimension units such as [_dp]
- `AApplication::activated` ([app-lifetime]) is not wired to `openURL` yet, so it is never emitted on iOS.
  `AApplication::requestSingleInstanceLock` always succeeds.


## Build the example app for iOS

From an AUI checkout on macOS with Xcode and Ninja, build an unsigned example app.
Configure code signing before installing it on a device.

```sh
cmake -S . -B build-ios -G Ninja -DAUI_BUILD_FOR=ios -DAUI_BUILD_EXAMPLES=TRUE -DAUI_IOS_CODE_SIGNING_REQUIRED=FALSE
cmake --build build-ios --target apps
```
