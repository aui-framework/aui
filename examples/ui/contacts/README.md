# AUI Contacts

<!-- aui:example ui -->
Usage of [AUI_FOR] to make a contacts-like application.

![](imgs/Screenshot_20250328_153702.png)

The search field filters the same range that supplies the alphabetical index. When a search is active,
all matches belong to a single group, so the result skips the letter heading.

<!-- aui:snippet examples/ui/contacts/src/main.cpp contactsList -->

The selected contact is a range with zero or one element. Opening the editor creates a copy of the contact.
**Done** writes the copy back to the original and **Discard** drops the copy.

<!-- aui:snippet examples/ui/contacts/src/view/ContactDetailsView.cpp contactDetails -->
