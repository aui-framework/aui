---
name: cpp-style
description: Alex's C++ code style (author of AUI). Load before writing, refactoring or reviewing any C++ code in any project — beautiful readable code, declarative macros/DSLs, designated initializers as named args, AUI types (AString/AStringView/AOptional/AArc/AVector), std::variant as Rust enums with exhaustive match, no raw pointers or out-params, std::array/std::size, single source of truth, constexpr, if constexpr/requires instead of enable_if, early returns, RAII and narrow scopes, careful ownership (std::move/std::exchange), C++20 coroutines, "{}"_format / fmt::format / std::format instead of printf-family, APath instead of std::filesystem, changes to AUI are encouraged (submit a PR), memory safety by construction (a borrow never outlives its owner, the signature says how objects are used, range-for/std::ranges instead of index loops).
---

# C++ style

Alex (the author of AUI) writes C++20 and expects the same in any C++ project; AUI types (item 3) apply where the project is built on AUI. Examples are taken from i-love-kuni and AUI.

**Memory safety is a property of the style, not of the language.** Code written this way has practically no segfaults, leaks or memory corruption — not because C++ checks anything, but because the rules below leave no way to write such a bug: no raw pointers, no C arrays, no hand-rolled index loops, no size written twice, ownership readable from the signature, and no borrow that outlives the place where its owner lives. A mistake that does slip through trips an assert at the line that caused it, not a segfault three files away. So a memory bug is never "C++ being C++": it is a specific place where this style is violated — a pointer, an index, a duplicated size, a reference that escaped its scope. Replace the construct; don't pad around it with null checks and try/catch. The discipline is Rust's (ownership, borrows that don't outlive the owner, exhaustive `match`) applied by the structure of the code itself — no borrow checker and no other language needed.

**Prefer the construct that cannot be misused.** This is the fallback for cases the items below don't cover: of the constructs that would work, pick the one whose wrong use is a compile error or can't be written at all — a container over pointer + size, range-for over an index, a value or a smart pointer over a reference that has to outlive its scope, `std::variant` + `match` over a flag with scattered fields (item 8).

1. **Beauty and readability.** Code should be pleasant to look at: short lines that read like phrases, no noise. Named arguments — via C++20 aggregate/designated initialization:
   ```cpp
   struct ChapterArgs {
       AString title;
       AString subtitle;
       Pov pov = Pov::PAPIK;
   };

   panel({ .rect = { 0.5f, 0, 0.5f, 0.35f }, .bg = img::prologue::call_him, .focus = { 0.5f, 0.45f } });
   co_await papik(Say { .text = "Не читал.", .kind = BubbleKind::THOUGHT, .at = Point { 0.14f, 0.11f } });
   co_await ch3({ .agency = KuniAgency::OWN });
   ```
2. **Declarative style.** Describe "what", not "how"; registration/boilerplate is hidden behind a macro that reads like a keyword.
   - gtest-style sandbox: the macro declares a function and registers it statically.
     ```cpp
     #define KN_SANDBOX(name)                                                        \
         static ::kn::Scene<> kn_sandbox_##name();                                   \
         [[maybe_unused]] static const bool kn_sandbox_registered_##name =           \
             ::kn::detail::registerSandbox(#name, &kn_sandbox_##name);               \
         static ::kn::Scene<> kn_sandbox_##name()

     KN_SANDBOX(pr_nika_call) { co_await story::prNikaCall(); }
     ```
   - Entry point without platform-specific main/WinMain:
     ```cpp
     AUI_ENTRY {
         _new<CounterWindow>()->show();
         return 0;
     }
     ```
   - Declarative UI in AUI, `AProperty` + `AUI_REACT` for bindings, `AUI_OVERRIDE_STYLE` for in-place styles:
     ```cpp
     class CounterWindow : public AWindow {
     public:
         CounterWindow() : AWindow("AUI - 7GUIs - Counter", 200_dp, 100_dp) {
             setContents(Centered {
               Horizontal {
                 Label { AUI_REACT("Count: {}"_format(mCounter)) },
                 Button { Label { "Count" }, [this] { mCounter += 1; } },
               } AUI_OVERRIDE_STYLE { LayoutSpacing { 4_dp } },
             });
         }

     private:
         AProperty<int> mCounter;
     };
     ```
   - In the same spirit:
     ```cpp
     auto tf = _new<ATextField>() AUI_LET { it->setText("Hello!"); };
     AUI_DEFER { mHud->setVisibility(Visibility::VISIBLE); };
     jobs.emplace_back(k, AUI_THREADPOOL { return decode(k); });

     // the script reads like a play
     co_await narrate("Следующий вечер. Созвон. Восемь.");
     co_await nika("Погоди. Погоди, он сейчас скажет «я не такой, как все».");
     co_await he("Не скажет.");
     ```
3. **AUI types, if the project is built on AUI:** `AStringView` instead of `std::string`/`const char*`/`std::string_view` in parameters, `AString` for an owning string; `AOptional` instead of `std::optional`; `AArc`/`AWeakArc` (and `_<T>`/`_new<T>`) instead of `std::shared_ptr`/`std::weak_ptr`; `AVector` instead of `std::vector`; `AFuture` instead of `std::future`.
   ```cpp
   void achievement(AStringView id);
   AOptional<AString> music;   // changed music; empty string = stop
   ```
   **String parameters — never `const AString&` / `const std::string&`.** A const reference to a string makes no sense: for reading take a view (`AStringView` in AUI, `std::string_view` outside AUI); if the function needs an owning string (store it in a field, keep it alive across a `co_await` in a coroutine, pass ownership further) — take the string **by value** and `std::move` it in.
   ```cpp
   void setTitle(const AString& title);                 // no
   void log(const std::string& msg);                    // no
   void log(std::string_view msg);                      // yes (non-AUI)
   bool contains(AStringView needle) const;             // yes — read only
   void setTitle(AString title) { mTitle = std::move(title); }  // yes — stored
   AFuture<> send(AString payload) { co_await connect(); co_await write(payload); } // yes — a view would dangle after co_await
   ```
4. **`std::span`** instead of a pointer + size pair:
   ```cpp
   void upload(const char* data, size_t size);   // no
   void upload(std::span<const std::byte> data); // yes
   ```
5. **No raw pointers.** Ownership — smart pointers / containers; non-owning access — references. `new`/`delete` — only where there is no other way.
6. **No mutable out-parameters.** The result is returned by value (as a struct if there are several fields):
   ```cpp
   bool tryParse(AStringView s, int& result);   // no
   AOptional<int> tryParse(AStringView s);       // yes
   ```
7. **Modern C++20:** coroutines, designated initializers, `enum class`, lambdas, ranges.
   ```cpp
   struct promise_type : detail::PromiseValue<T> {
       Scene get_return_object() { return Scene { std::coroutine_handle<promise_type>::from_promise(*this) }; }
   };
   ```
8. **`std::variant` as a Rust enum with fields.** Alternatives are separate structs (with data if needed), the sum type is a `std::variant`; dispatch is an exhaustive `match` via an overload set, so a forgotten branch is a compile error. A flag enum + scattered fields is not the style.
   ```cpp
   struct ChoosePerfect { static constexpr auto remembers = &he; };
   struct ChoosePeek {};
   struct ChooseForget {};
   using Choice = std::variant<ChoosePerfect, ChoosePeek, ChooseForget>;

   template <typename... Fs>
   struct Overloaded : Fs... {
       using Fs::operator()...;
   };

   template <typename V, typename... Fs>
   decltype(auto) match(V&& variant, Fs&&... fs) {
       return std::visit(Overloaded<std::decay_t<Fs>...> { std::forward<Fs>(fs)... }, std::forward<V>(variant));
   }

   auto c = co_await choose<world::care::Cover>(L, {
       { .text = "«Да, извини. Уснул»", .pick = world::care::CoverHer {} },
       { .text = "«Это не я»", .pick = world::care::CoverNotMe {} },
   });
   co_await match(c, [](world::care::CoverHer) { return coverHer(); }, [](world::care::CoverNotMe) { return notMe(); });
   ```
9. **A thought-out ownership model:** `std::move` when transferring ownership, `std::exchange` for "take and reset", `std::swap`, `std::forward` in templates. Move constructors are `noexcept`, copying is explicitly `delete`d if ownership is unique.
   ```cpp
   Scene(Scene&& o) noexcept : mHandle(std::exchange(o.mHandle, {})) {}
   Scene& operator=(Scene&& o) noexcept {
       if (this != &o) {
           reset();
           mHandle = std::exchange(o.mHandle, {});
       }
       return *this;
   }
   Scene(const Scene&) = delete;

   bubbles.push_back(std::move(b));
   std::exchange(mResume, {}).resume();
   StepResult result = std::exchange(mPending, {});
   ```
10. **No C-style arrays, no hardcoded sizes.**
    ```cpp
    int arr[5];                                    // no
    std::array<int, 5> arr;                        // yes
    for (size_t i = 0; i < sizeof(arr) / sizeof(arr[0]); ++i)  // no
    for (size_t i = 0; i < std::size(arr); ++i)                // yes, if the index is needed (item 22)
    for (auto& v : arr)                                        // yes

    constexpr std::array<const char*, 64> CP1251_HIGH = { ... };
    ```
11. **Single source of truth** (follows from item 10). A size, list, name or mapping is defined in exactly one place, everything else is derived from it (`std::size`, CTAD, a `constexpr` table, macro registration like `KN_SANDBOX`). Don't duplicate one piece of knowledge in two places that have to be kept in sync by hand.
12. **`constexpr` wherever possible** — functions in headers are marked `constexpr` when they can be.
13. **Templates — yes, SFINAE cascades — no.** Templates are welcome, but readability comes first: `if constexpr` and `requires`/concepts instead of `std::enable_if_t`, `void_t` tricks and nested traits ladders.
    ```cpp
    template <typename T>
    concept Remembered = requires { T::remembers; };

    template <typename T>
    void rememberEvent() {
        if constexpr (Remembered<T>) {
            using R = std::remove_cvref_t<decltype(T::remembers)>;
            if constexpr (std::is_pointer_v<R>) {
                remember(*T::remembers);
            } else {
                for (const Character* c : T::remembers) remember(*c);
            }
        }
    }
    ```
14. **Flat code via early returns.** No `if`-inside-`if` staircases; if early returns can't flatten it — split the function into smaller ones (decomposition/composition).
    ```cpp
    int bad(int a, int b) {
      if (a > 5) {
        if (b < 3) {
          return a;
        }
      }
      return b;
    }
    int good(int a, int b) {
      if (a <= 5) {
        return b;
      }
      if (b >= 3) {
        return b;
      }
      return a;
    }
    ```
    Exception — a type implicitly convertible to bool (pointer, `AOptional`, `std::optional`): nesting with a declaration in the condition is fine here, it narrows the scope:
    ```cpp
    if (auto result = tryParse(...)) {
      ...
    }
    ```
15. **RAII everywhere.** Any paired acquire/release (mutex, global state, resource, visibility flag) goes through an object with a destructor, not manual pairs of calls; `std::unique_lock`/`std::scoped_lock`, custom guard structs, `AUI_DEFER`.
    ```cpp
    struct CurrentGuard {
        Director* previous;
        explicit CurrentGuard(Director* d) : previous(std::exchange(gCurrent, d)) {}
        ~CurrentGuard() { gCurrent = previous; }
    };

    void Director::step() {
        CurrentGuard guard(this);
        ...
    }   // gCurrent is restored on any exit, including exceptions

    AUI_DEFER { mHud->setVisibility(Visibility::VISIBLE); };
    ```
16. **Minimal scope — when it's elegant.** An object lives exactly as long as it's needed: a declaration in the `if`/`for` condition, a nested `{ }` block under a lock, a lambda/IIFE to initialize a `const` value. No artificial blocks for the sake of blocks.
    ```cpp
    {
        std::unique_lock lock(mMutex);
        mQueue.push_back(std::move(job));
    }   // lock released before notify
    mCv.notify_one();

    if (auto result = tryParse(text)) {
        use(*result);
    }   // result is not visible past this point

    const auto size = [&] {
        if (compact) return 16_dp;
        return 24_dp;
    }();
    ```
    **IIFE (immediately invoked lambda expression)** — the go-to technique for two goals at once: (a) narrow the lifetime of a helper entity (lock, temporary buffer, iterator) to a single expression and (b) declare the result `const`, even if computing it takes several steps, branches or acquiring a resource. Instead of "declare a non-const variable, fill it in a nested block" — a lambda invoked immediately with `()`:
    ```cpp
    // a copy taken under the mutex
    const auto entities = [&] {
        std::unique_lock lock(mEntityPools);
        return mEntities;
    }();   // lock already released, entities is const

    // not like this:
    decltype(mEntities) entities;   // not const, lives empty until filled
    {
        std::unique_lock lock(mEntityPools);
        entities = mEntities;
    }
    ```
17. **No `printf`/`sprintf`/`snprintf`/`fprintf`.** String formatting: `"Counter: {}"_format(i)` in AUI projects, `fmt::format("Counter: {}", i)` if fmt is available, `std::format` as a last resort. Output goes through the project's logger (`ALogger::info(LOG_TAG) << ...`) or a stream, not C printf.
    ```cpp
    std::snprintf(number, sizeof(number), "%04d", ++index);   // no
    fprintf(stderr, "frame ms=%.2f\n", ms);                    // no
    auto number = "{:04}"_format(++index);                     // yes
    ALogger::info(LOG_TAG) << "frame ms={:.2f}"_format(ms);    // yes
    ```
18. **Apostrophe digit separators in numeric literals.** Write long integers with `'`: `32'768`, `1'000`, `1'000'000` — not `32768`, `1000`.
    ```cpp
    constexpr auto MAX_TEXTURE = 32'768;   // yes
    constexpr auto MAX_TEXTURE = 32768;    // no
    ```
19. **Prefer user-defined literals (`operator""`) over bare numbers.** Units go into the literal itself: `4_dp`, `8_dp`, `12_dp`, `16_dp`, `8_pt`, `1_px`; time — `1s`, `500ms` (`std::chrono_literals`), not `1000`/`0.5f` "in seconds/milliseconds".
    ```cpp
    setMargin(16_dp);                       // yes
    setFontSize(8_pt);
    setBorder(1_px);
    std::this_thread::sleep_for(500ms);     // yes
    setMargin(16);                          // no
    sleep_for(std::chrono::milliseconds(500)); // no
    ```

20. **No `std::filesystem`.** Files and paths go through `APath` (and `APathView`) from AUI; if the needed operation is missing there, extend `APath` (see item 21) instead of pulling `std::filesystem` into application code. `std::filesystem` is acceptable only for non-AUI applications. The reason for this is lack of ABI stability of std::filesystem.
    ```cpp
    std::filesystem::permissions(file.toStdString(), std::filesystem::perms::owner_read | std::filesystem::perms::owner_write); // no
    auto cwd = std::filesystem::current_path().string();                                                                        // no
    file.chmod(0600);                 // yes
    auto cwd = APath::workingDir();   // yes
    ```
    First check what `APath` can already do: `chmod`, `workingDir`, `makeDirs`, `listDir`, `isRegularFileExists`, `move`, `removeFile`, etc.

21. **Changes to AUI are encouraged. Submit a PR to AUI.** If AUI lacks a function, overload, type or fix that the code needs, don't work around it in the application (local helpers, falling back to `std::`/platform APIs, copy-pasted patches) — make the change in AUI itself and submit a PR to AUI (https://github.com/aui-framework/aui).

22. **Range-for and `std::ranges` instead of index loops.** A loop over elements has no position to get wrong: no `<=` where `<` was meant, no stale `i`. Use `for (const auto& x : xs)` and the `std::ranges` algorithms (`find`, `find_if`, `any_of`, `count_if`, `sort`, `copy`) instead of hand-written counter and iterator loops. An index is acceptable only when the position itself is the task (neighbours on a ring, parallel containers) — and then its bound comes from the container (`std::size(xs)`, items 10–11).
    ```cpp
    bool found = false;                                   // no
    for (size_t i = 0; i < WORDS.size(); ++i) {
        if (WORDS[i] == w) { found = true; break; }
    }

    if (std::ranges::find(WORDS, w) != WORDS.end()) return 0;   // yes (`std::ranges::contains` is C++23)
    return std::ranges::any_of(s, [](char32_t c) { return c >= 0x400 && c <= 0x4FF; });
    const auto counted = std::ranges::find(stats.options, cut(option), &OptionCount::option);

    normalize(pos[(i + 1) % count] - pos[i]);   // yes — an index, because the neighbour is the task (kn/Race.cpp)
    ```
23. **A borrow doesn't outlive the scope where its owner's lifetime is visible.** A reference, `AStringView` or `std::span` is the right tool while the owner lives in the same file — ideally in the same function: a parameter used during the call, a local, a range-for variable. As soon as the borrow has to survive that — a field, a lambda or callback invoked later, a value kept across `co_await`, a return value — store by value or hold an owning pointer (`AArc`, `std::unique_ptr`, `std::shared_ptr`). If answering "is it still alive here?" takes opening another file, the object is stored wrong.
    ```cpp
    struct Bubble {
        AStringView text;          // no — points into a string nobody here keeps alive
        const Character* speaker;  // no — who owns the character?
    };
    struct Bubble {
        AString text;              // yes — owns
        AArc<Character> speaker;   // yes — keeps alive
    };

    AStringView title = "Chapter {}"_format(i);   // no — a view of a temporary, dead at the end of this line
    AString title = "Chapter {}"_format(i);       // yes

    getThread()->enqueue([&state] { flush(state); });         // no — runs later; `state` may be gone
    getThread()->enqueue([done = mOnDone] { done(); });       // yes — owns what it uses
    getThread()->enqueue([self = weak_from_this()] { ... });  // yes — doesn't keep the object alive, re-checks
    ```
    The exception is a borrow whose owner is guaranteed by construction to outlive it (a static table, a parent that owns the borrower) — and then the guarantee is written next to the borrow:
    ```cpp
    const RedrawDialog::Args& mArgs;   // the window's, it outlives its tabs
    ```
24. **The signature says how every object is used.** A declaration alone tells who owns what after the call and how long a borrow lasts; the body never does more than the signature promises.

    | Written as | Meaning |
    |---|---|
    | `T x` | takes its own copy; the caller may `std::move` it in and doesn't use it afterwards |
    | `const T&`, `T&`, `AStringView`, `std::span` | borrowed for the call only: read (or modified in place), never stored |
    | `AArc<T>` / `std::shared_ptr<T>` | shares ownership; may be stored |
    | `std::unique_ptr<T>` | takes exclusive ownership; `std::move`/`std::exchange` are used to transfer it |
    | returns `T`, `AOptional<T>` | a new value — hence no out-parameters (item 6) |
    | returns `T&`, `AStringView`, `std::span` | a borrow of something the caller already owns (`operator[]`, a getter) |

    If the body needs more than the signature promises — keep the string, call back later — change the signature, not the promise (that is what item 3 does for strings).

25. **A view never outlives the full expression of its owner.** Every method of an AUI owner that returns a borrow into itself — `AString::view()/substr()/trim*/utf8()`, `AVector`/`ADeque`/`AMap`/`AStringVector` `first()/last()/front()/back()/at()/operator[]`, `AByteBuffer::slice()/at<T>()`, `APath::view()/extension()/string()`, `AImage::buffer()/rawDataAt()` — is valid until the end of the full expression it was taken in and no longer. A temporary owner (`AString("x")`, `x.split('\n')`, `AByteBuffer::fromString("x")`) dies at that semicolon, so its borrow is garbage from the next statement on. AUI deletes the rvalue overloads of exactly these methods, so the trap is a compile error:
    ```cpp
    auto line = AString(page.note).split('\n').first().trim();  // no — compile error: first() and trim() are called on temporaries
    const AStringVector lines = AString(page.note).split('\n');
    const auto line = lines.first().trim();                     // yes — owner is named, lives on
    const AString line = lines.first().trim();                  // yes — copying in the same expression is always safe
    ```
    The fix is always one of the two: name the owner (a local, a field), or copy within the same expression (`AString(x.trim())`, `AString(v.first())`).

    What the deleted overloads do **not** catch — and what stays legal on purpose:
    - the implicit conversions `operator AStringView()` / `operator AByteBufferView()`: `f(AString("x"))` inside one expression is safe and is how the framework is written; `AStringView sv = AString("x");` (bound to a name) still dangles after the statement;
    - `begin()`, `end()`, `data()` on temporaries: iterators and pointers are consumed by range pipelines and `f(tmp.data(), tmp.size())` within the same expression; deleting them would break idiomatic ranges code;
    - a borrow kept by a lambda, a struct field or across `co_await` — that is item 23's territory, by discipline;
    - chaining through a fluent mutator: `for (auto x : AVector{3, 1, 2}.sort())` dangles (sort() returns `AVector&` into the temporary; the loop body runs after it died) and compiles. Mutate a named container.

    When such a bug slips through anyway, it looks like bytes at the beginning of a string that change between runs; a sanitizer build (ASan) flags use-after-free, a release build does not.

**How to apply:** write new code in this style from the start and bring the code you touch in line with it; if an API forces you to write an out-parameter or a raw pointer — wrap it in a function that returns a value/AOptional. If a new registration-like entity is called for, prefer a declarative macro/aggregate arguments over an imperative chain of calls.
