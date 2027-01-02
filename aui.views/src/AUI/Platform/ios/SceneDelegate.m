/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

//
//  SceneDelegate.m
//  test
//
//  Created by Alexey Titov on 02.12.2021.
//

#import "SceneDelegate.h"
#import "AUIViewController.h"
#import "AUIView.h"

@interface SceneDelegate ()

@end

extern void auiSceneAppearanceChanged(UIWindowScene* scene);

@implementation SceneDelegate


- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)connectionOptions {
    CGRect rect = [[UIScreen mainScreen] bounds];
    self.window = [[UIWindow alloc] initWithFrame:rect];
    self.window.windowScene = (UIWindowScene *)scene;
    auiSceneAppearanceChanged(self.window.windowScene);
    
    AUIViewController* vc = [[AUIViewController alloc] initWithNibName:nil bundle:nil];
    vc.view = [[AUIView alloc] initWithFrame:[[UIScreen mainScreen] bounds]];
    
    
    self.window.rootViewController = [[UINavigationController alloc] initWithRootViewController: vc];
    [self.window makeKeyAndVisible];
    
    
    [(AUIView*)vc.view startAnimation];
}


- (void)windowScene:(UIWindowScene*)scene didUpdateCoordinateSpace:(id<UICoordinateSpace>)previousSpace
        interfaceOrientation:(UIInterfaceOrientation)previousOrientation traitCollection:(UITraitCollection*)previousTraits {
    auiSceneAppearanceChanged(scene);
}

- (void)sceneDidDisconnect:(UIScene *)scene {
    // Called as the scene is being released by the system.
    // This occurs shortly after the scene enters the background, or when its session is discarded.
    // Release any resources associated with this scene that can be re-created the next time the scene connects.
    // The scene may re-connect later, as its session was not necessarily discarded (see `application:didDiscardSceneSessions` instead).
}


- (void)sceneDidBecomeActive:(UIScene *)scene {
    // Called when the scene has moved from an inactive state to an active state.
    // Use this method to restart any tasks that were paused (or not yet started) when the scene was inactive.
}


- (void)sceneWillResignActive:(UIScene *)scene {
    // Called when the scene will move from an active state to an inactive state.
    // This may occur due to temporary interruptions (ex. an incoming phone call).
}


- (void)sceneWillEnterForeground:(UIScene *)scene {
    // Called as the scene transitions from the background to the foreground.
    // Use this method to undo the changes made on entering the background.
}


- (void)sceneDidEnterBackground:(UIScene *)scene {
    // Called as the scene transitions from the foreground to the background.
    // Use this method to save data, release shared resources, and store enough scene-specific state information
    // to restore the scene back to its current state.
}

@end
