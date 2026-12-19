### Project C++ Style Guide

This guide outlines the coding standards for the project, emphasizing memory safety, concurrency best practices, clarity, and maintainability. Adherence to these guidelines is crucial for producing robust, high-quality software.

---

#### **I. General Principles**

1.  **Safety First**: Prioritize memory safety, thread safety, and robust error handling.
2.  **Clarity and Readability**: Code should be easy to understand, even for those unfamiliar with the specific module.
3.  **Maintainability**: Design for future changes and extensions.
4.  **Performance**: Optimize where necessary, but not at the expense of clarity or correctness without justification.
5.  **Modern C++**: Leverage C++17/20 features to write expressive and efficient code.

#### **II. Memory Management and Resource Ownership**

The cornerstone of memory safety in this project is the strict application of RAII (Resource Acquisition Is Initialization) and smart pointers.

1.  **Eliminate Raw Owning Pointers**:
    *   **Rule**: Never use `new` and `delete` directly for managing object lifetimes in new C++ code.
    *   **Rationale**: Manual memory management is a primary source of memory leaks, double-frees, and use-after-free bugs.

2.  **Prefer `std::unique_ptr` for Exclusive Ownership**:
    *   **Rule**: Use `std::unique_ptr<T>` when an object has a single, clear owner. It provides exclusive ownership semantics and is lightweight.
    *   **Example**:
        ```cpp
        // YES
        std::unique_ptr<MyObject> obj = std::make_unique<MyObject>();
        // NO (owning raw pointer)
        MyObject* obj = new MyObject();
        ```

3.  **Use `std::shared_ptr` for Shared Ownership**:
    *   **Rule**: Employ `std::shared_ptr<T>` when multiple entities need to share ownership of an object, such as `GeoMapf` raster data throughout the application.
    *   **Example (from `fw_mainclifunc.h`)**:
        ```cpp
        // YES
        std::shared_ptr<GeoMapf> dem = std::make_shared<GeoMapf>();
        ```

4.  **Always Use `std::make_shared` / `std::make_unique`**:
    *   **Rule**: When creating smart pointers, use `std::make_shared<T>(...)` and `std::make_unique<T>(...)` instead of `new T(...)` followed by `std::shared_ptr<T>(...)`.
    *   **Rationale**: This is safer (prevents potential resource leaks if an exception occurs during argument evaluation) and often more efficient (single allocation for object and control block for `shared_ptr`).

5.  **Raw Pointers and References for Non-Owning Access**:
    *   **Rule**: Raw pointers (`T*`) or references (`T&`) should *only* be used to observe objects whose lifetime is managed elsewhere (e.g., by a smart pointer in an outer scope).
    *   **Prefer `const T&`**: For function parameters that do not modify the object and must not be null.
    *   **Prefer `T&`**: For function parameters that modify the object and must not be null.
    *   **Use `T*`**: When the object might legitimately be null, or for interoperability with C-style APIs. Always check for `nullptr` before dereferencing.
    *   **Example (from `ffinputprepare.h`)**:
        ```cpp
        // YES (non-owning reference)
        inline void CLIHelpPrinting(ArgParser &parser);
        // YES (non-owning raw pointer, check for null)
        if (demh == nullptr) { /* handle error */ }
        ```

6.  **Handling C-style APIs and Legacy Code**:
    *   **Rule**: When interfacing with C-style APIs that return raw pointers (e.g., `GeoMapf *` from `GetAndWarpRTMap`), immediately transfer ownership to a smart pointer or use helper functions like `Safe_Delete_MapVector` to ensure proper cleanup.
    *   **Example (from `ffinputprepare.h`)**:
        ```cpp
        // Immediately transfer ownership
        std::vector<std::shared_ptr<GeoMapf>> smart_maps;
        for(GeoMapf* ptr : raw_maps) {
            smart_maps.emplace_back(ptr); // Takes ownership
        }
        // Or use a dedicated cleanup function if ownership is not transferred
        Safe_Delete_MapVector(raw_maps);
        ```
    *   **Note**: The `SAFE_DELETE` macro should be replaced with `delete` or, ideally, the underlying raw pointer usage should be refactored to use smart pointers. For `extern "C"` functions like `ff_do_algo_fastflood`, raw pointers are acceptable at the API boundary, but internal C++ logic should still adhere to smart pointer rules.

#### **III. Concurrency and Parallelism**

Effective use of parallelism requires careful management to avoid data races and ensure correctness.

1.  **Protect Shared Mutable Data with `std::mutex` and `std::lock_guard`**:
    *   **Rule**: Any data that can be accessed and modified by multiple threads concurrently must be protected by a `std::mutex`. Use `std::lock_guard` for RAII-style mutex locking to prevent deadlocks and ensure locks are released.
    *   **Example (from `ffinputprepare.h`)**:
        ```cpp
        std::mutex osm_mutex;
        // ...
        std::lock_guard<std::mutex> lock(osm_mutex);
        // Access/modify shared data here
        ```

2.  **OpenMP for Loop-Level Data Parallelism**:
    *   **Avoid OpenMP for New Code; Use Compile-Time Guards**: OpenMP is generally discouraged for new code due to its limited compatibility with WebAssembly. If OpenMP pragmas (`#pragma omp parallel`) are used for loop-level data parallelism, they *must* be guarded by a compile-time option (e.g., `#if FF_HAS_OMP`) to allow for builds without OpenMP support. When used, clearly define `private`, `shared`, and `reduction` clauses to manage data visibility and avoid races.
    *   **Example (from `fw_mainclifunc.h`)**:
        ```cpp
        #if FF_HAS_OMP
        #pragma omp parallel
        {
            #pragma omp single
            {
                FF::coutI << "Number of threads: " << omp_get_num_threads() << " " << std::thread::hardware_concurrency() << std::endl;
            }
        }
        #endif
        ```
    *   **Note**: If enabled, `omp_set_num_threads` should be used to configure the number of threads.

3.  **`std::thread` for Task Parallelism**:
    *   **Rule**: For parallelizing distinct, independent tasks, use `std::thread`. Always ensure threads are `join()`-ed before they go out of scope to prevent resource leaks and program termination issues.
    *   **Example (from `fw_mainclifunc.h` `autohazard` section)**:
        ```cpp
        std::vector<std::thread> threads;
        threads.emplace_back([&all_inputs, current_index = i + j]() {
            // Thread-local work
        });
        // ...
        for (auto& t : threads) {
            if (t.joinable()) {
                t.join();
            }
        }
        ```

4.  **Utilize Thread Pools (`BS::thread_pool`, `GetTPool()`)**:
    *   **Prefer Thread Pools (`BS::thread_pool`, `GetTPool()`) for Parallelism**: This is the *preferred* and most flexible mechanism for managing concurrency. Use the project's `BS::thread_pool` or `GetTPool()` utility for both task-based and data-parallel workloads. This approach is more WebAssembly-friendly and avoids the overhead of creating and destroying `std::thread` objects for each task.
    *   **Example (from `ffinputprepare.h`)**:
        ```cpp
        BS::thread_pool pool(std::max<unsigned int>(1, std::thread::hardware_concurrency() - 1));
        // ...
        sm_fetcher = std::make_shared<ModelDataFetcher<GeoMapf>>(pool, [&, q_sm]() {
            return FetchFastModelSoilMoistureData(...);
        });
        // ...
        GetTPool().parallel_for(0, vtot->nrRows(), [&](int r) { /* ... */ });
        GetTPool().waitext();
        ```

5.  **Background Work of the Interface: `FHRunInBackground`**:
    *   **Rule**: Work that must not hold up the window (downloads, sign in, lookups) runs with `FHRunInBackground` (`common/threading/background.h`), not with a detached `std::thread`: an exception in it is caught and reported (one that leaves a detached thread ends the program), the tasks are counted and no new ones start when the program stops. Send results to the window with `UIPost`.

6.  **Minimize Global Mutable State**:
    *   **Rule**: Avoid global variables that can be modified by multiple threads. If unavoidable, ensure they are rigorously protected by mutexes or are atomic.

#### **IV. Code Structure and Organization**

The project follows a modular structure, with clear responsibilities for different components.

1.  **Main CLI Function (`fw_mainclifunc.h`)**:
    *   **Role**: The primary entry point for the command-line interface. Handles argument parsing, high-level workflow orchestration (input preparation, model execution, output writing), and overall program flow.

2.  **Input Preparation (`ffinputprepare.h`, `fwinputprepare.h`)**:
    *   **Role**: Responsible for processing command-line arguments into structured input data (`FWInputs`), downloading/loading geospatial data (DEMs, land use, rainfall, etc.), and performing initial preprocessing steps (e.g., DEM filtering, channel estimation, depression analysis).

3.  **Model Logic (`fastwind.h`, `fastflood.h`)**:
    *   **Role**: Contains the core simulation algorithms. These files should be self-contained and focus purely on the physics and numerical methods of the respective models.
    *   **`fastwind.h`**: Implements the mass-consistent diagnostic wind model.
    *   **`fastflood.h`**: Implements the rapid diagnostic flood model.

4.  **Output Handling (`fwoutput.h`, `ffoutput.h`)**:
    *   **Role**: Manages writing simulation results to disk in various formats.

5.  **Utility and Common Components**:
    *   **`climodelinputs.h`**: Defines common structures and constants for climate models.
    *   **`fferror.h`**: Provides a consistent error reporting mechanism (`FF::coutE`).
    *   **`map/map.h`**: Core geospatial raster data structures (`GeoMapf`).
    *   **`cl/clargparser.h`**: Command-line argument parsing utility.
    *   **`geospatial/map/algorithms.h`**: General geospatial raster algorithms.
    *   **`common/threading/parallel.h`**: Thread pool and parallelization utilities.

6.  **Header Guards**:
    *   **Rule**: All header files must include `#ifndef`/`#define`/`#endif` guards to prevent multiple inclusions. The macro name should be unique and follow the pattern `PROJECT_FILENAME_H`.
    *   **Example**:
        ```cpp
        #ifndef FW_MAINCLIFUNC_H
        #define FW_MAINCLIFUNC_H
        // ...
        #endif // FW_MAINCLIFUNC_H
        ```

7.  **Include Order**:
    *   **Rule**: Maintain a consistent include order:
        1.  System headers (`<vector>`, `<string>`)
        2.  External library headers (`<Eigen/Core>`, `json/json.hpp`)
        3.  Project common headers (`../common/defines.h`, `../common/fferror.h`)
        4.  Project specific headers (`../climodelinputs.h`, `map/map.h`)

8.  **Namespace Usage**:
    *   **Rule**: Prefer explicit qualification (e.g., `FF::coutI`, `pcr::isMV`). `using namespace` directives are generally discouraged in header files and should be limited to `.cpp` files or function scopes.

#### **V. Naming Conventions**

Consistency in naming improves readability and reduces cognitive load.

1.  **Variables**: `camelCase` (e.g., `ff_input_token`, `num_cores`, `local_input`).
2.  **Functions**: `CamelCase` for public API functions (e.g., `FWInputPrepare`, `GetAndWarpRTMap`), `snake_case` for internal or helper functions (e.g., `getExecutableDirectory`). Be consistent within a module.
3.  **Classes/Structs**: `CamelCase` (e.g., `ArgParser`, `FWInputs`, `GeoMapf`).
4.  **Macros/Constants**: `UPPER_SNAKE_CASE` (e.g., `FASTHAZARD_VERSION_STRING`, `FF_HAS_OMP`, `PJ_DEFAULT_CTX`).
5.  **Member Variables**: No specific prefix/suffix observed in the provided code (e.g., `input.angle`, `input.ff_input_token`). Follow this existing pattern.

#### **VI. Error Handling and Preconditions**

Robust error handling is critical for reliable software.

1.  **Return Codes for Function Status**:
    *   **Rule**: Functions indicating success or failure should return an `int`. `0` indicates success, and negative values (`-1`, etc.) indicate an error.
    *   **Example (from `fw_mainclifunc.h`)**:
        ```cpp
        if(parse_args(g_parser, argc, argv) < 0) {
            FF::coutE << "Error encountered while parsing input: " << FFLastError() << std::endl;
            return -1;
        }
        ```

2.  **Use `FF::coutE` for Error Messages**:
    *   **Rule**: All error messages intended for the user or logs should be output using the `FF::coutE` stream for consistent formatting and redirection.

3.  **Validate Inputs Early**:
    *   **Rule**: Always validate function arguments, command-line inputs, and data integrity as early as possible. Check for null pointers, out-of-range values, empty containers, and incorrect types.

4.  **`nullptr` Checks**:
    *   **Rule**: Before dereferencing any pointer (raw or smart), always check if it is `nullptr`, especially if it comes from an external source or a function that can fail.
    *   **Example (from `fwinputprepare.h`)**:
        ```cpp
        if(demh == nullptr) {
            FF::coutE << "Error while downloading dem raster: " <<parser.GetValue("d_dem",0) <<  std::endl;
            return -1;
        }
        ```

5.  **Exceptions for Exceptional Conditions**:
    *   **Rule**: Use C++ exceptions for truly exceptional, unrecoverable errors that indicate a programming bug or a severe system failure. Avoid using exceptions for expected error conditions that can be handled locally.

6.  **No Silent `catch (...) {}`**:
    *   **Rule**: A number that may not be a number is read with `TryParseNumber` / `NumberOr` (`util/textnumber.h`), not with `std::stod` in a `try` with an empty `catch`. Where an exception is caught, report it (`FF::coutE`, the log of the tool, or `std::cerr` in the interface) or say in a comment why it can be ignored. Every path of a function that returns a value returns one (`-Wreturn-type` is a bug, not a warning).

#### **VII. Modern C++ Features**

Embrace modern C++ idioms for cleaner, safer, and more efficient code.

1.  **`const` Correctness**:
    *   **Rule**: Use `const` extensively for variables, function parameters, and member functions to enforce immutability and improve code reasoning.
    *   **Example (from `fastwind.h`)**:
        ```cpp
        inline int FastWind(
            GeoMapf * in_DEM,
            GeoMapf * in_BH,
            const GeoMapf * in_N, // const pointer to const object
            const std::vector<float> &layers_z, // const reference
            // ...
        )
        ```

2.  **Use `nullptr`**:
    *   **Rule**: Always use `nullptr` instead of `NULL` or `0` for null pointer constants.

3.  **Range-Based `for` Loops**:
    *   **Rule**: Prefer range-based `for` loops for iterating over containers to enhance readability and reduce off-by-one errors.
    *   **Example (from `fw_mainclifunc.h`)**:
        ```cpp
        for (const auto& result_input : all_inputs) {
            // ...
        }
        ```

4.  **`std::vector`**:
    *   **Rule**: Prefer `std::vector` over raw C-style arrays for dynamic collections.

5.  **`std::optional`**:
    *   **Rule**: Use `std::optional<T>` to represent values that may or may not be present, avoiding magic values or complex pointer logic.

6.  **Lambdas**:
    *   **Rule**: Use lambda functions for concise, localized logic, especially with algorithms, parallel loops, and thread constructors.
    *   **Example (from `fw_mainclifunc.h` `autohazard` section)**:
        ```cpp
        threads.emplace_back([&all_inputs, current_index = i + j]() {
            // ...
        });
        ```

7.  **`std::chrono` and `std::filesystem`**:
    *   **Rule**: Utilize `std::chrono` for time measurements and `std::filesystem` for path manipulation, as seen in `fw_mainclifunc.h`.

#### **VIII. Code Clarity and Readability**

1.  **Comments**:
    *   **Rule**: Write clear, concise comments that explain *why* a particular piece of code exists or *how* a complex algorithm works, rather than simply restating *what* the code does. Document design decisions, assumptions, and non-obvious logic.
    *   **Doxygen-style comments**: Use for public API functions, classes, and complex data structures.

2.  **Indentation**:
    *   **Rule**: Use 4 spaces for indentation. Never use tabs.

3.  **Line Length**:
    *   **Rule**: Keep lines to a reasonable length (e.g., max 120 characters) to avoid horizontal scrolling. Break long lines logically.

4.  **Blank Lines**:
    *   **Rule**: Use blank lines to separate logical blocks of code, improving visual flow.

5.  **Avoid Magic Numbers**:
    *   **Rule**: Replace unexplained numeric literals with named constants (`const int`, `enum class`) or macros where appropriate.

6.  **`inline` Keyword**:
    *   **Rule**: Use `inline` for small, frequently called functions defined in header files, especially for helper functions that are logically part of the header's interface but not necessarily part of the public API. This is a common pattern in your `ffinputprepare.h`.

---

By consistently applying these guidelines, we aim to create a codebase that is robust, efficient, and easy for all developers (human or AI) to understand and contribute to.