#include "Dynamic.h"

_<AView> declarative::experimental::Dynamic::operator()() {
    return aui::Dynamic::render({ .content = std::move(content) });
}
