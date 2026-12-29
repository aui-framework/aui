#include "MainWindow.h"
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/View/ALabel.h>
#include <AUI/View/AButton.h>
#include <AUI/Platform/APlatform.h>

using namespace aui;

MainWindow::MainWindow() : AWindow("Project template app", 300_dp, 200_dp) {
    setContents(
        Centered {} += {
          Vertical {} +=
          {
            Centered {} +=
            {
              Label { .text = "Hello world from AUI!" },
            },
            Button { .onClick = [] { APlatform::openUrl("https://github.com/aui-framework/aui"); } } +=
            {
              Label { .text = "Visit GitHub repo" },
            },
            Button { .onClick = [] { APlatform::openUrl("https://aui-framework.github.io/"); } } +=
            {
              Label { .text = "Visit docs" },
            },
            Button { .onClick = [] { APlatform::openUrl("https://github.com/aui-framework/aui/issues/new"); } } +=
            {
              Label { .text = "Submit an issue" },
            },
          },
        });
}
