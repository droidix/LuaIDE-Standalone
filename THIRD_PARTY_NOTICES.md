# Third-party notices

LuaIDE includes source from Open 3D Engine, copyright Contributors to the Open 3D Engine Project. The imported files retain their original notices. See LICENSE, LICENSE_APACHE2.TXT and LICENSE_MIT.TXT for the O3DE terms. The older Qt reference in O3DE's original LICENSE is historical. The table identifies the software in this build.

| Component | Revision and use | Accompanying terms |
| --- | --- | --- |
| Lua | 5.1.5, 5.2.4, 5.3.6, 5.4.9 and 5.5.1, interpreters and standard libraries | MIT, third_party/licenses/Lua-5.1-5.4.txt and Code/3rdParty/lua/LICENSE.txt |
| mimalloc | 3.7.2, allocator | MIT, Code/3rdParty/mimalloc/LICENSE.txt |
| RapidJSON | 24b5e7a8b27f42fa16b96fc70aade9106cf7102f, headers for settings and serialization | Code/3rdParty/rapidjson/LICENSE.txt |
| RapidXML | 1.13, XML headers | Boost 1.0 or MIT, Code/3rdParty/rapidxml/LICENSE.txt |
| CityHash | 1.1.1, f5dc54147fcce12cefd16548c8e760d68ac04226 | MIT, Code/3rdParty/cityhash/LICENSE.txt |
| Qt | 6.12.0, O3DE macOS arm64 rev3 package, dynamically linked | LGPL 3.0, Qt/LICENSE, Qt/LGPL-3.0-only.txt, Qt/QT-NOTICE.TXT and third_party/licenses/GPL-3.0.txt |
| Open Sans | Fonts embedded by AzQtComponents | Apache 2.0, Code/Framework/AzQtComponents/AzQtComponents/Components/Fonts/Open_Sans/LICENSE.txt |
| Taskflow Array and Work Stealing Deque | Embedded AzCore headers | Code/Framework/AzCore/External/TaskflowArray/LICENSE and Code/Framework/AzCore/External/WorkStealingDeque/LICENSE |
| SHA-1, smart pointers, UTF-8 helpers | Embedded in AzCore and AZStd | third_party/licenses/Boost-LICENSE.txt, Boost-contributors.txt and utf8.txt |
| SIMD-oriented Fast Mersenne Twister | Embedded in AzCore | third_party/licenses/SFMT-LICENSE.txt |
| Alphanum algorithm | Dirk Jagdmann implementation retained in AZStd | third_party/licenses/Alphanum.txt |
| Qt flow layout example | Modified in AzQtComponents upstream | third_party/licenses/Qt-FlowLayout.txt |

The macOS package places the files above under LuaIDE.app/Contents/Resources/Licenses. In a source build the Qt notices are extracted under build/_deps/qt-src/qt. The package also includes Qt's SPDX component records for qtbase and qtsvg, including the bundled third-party copyright statements, licenses and source information. QtTest is used only for testing. The SDK and compiler are supplied by Apple. CMake, Ninja, Python, Jinja2 and MarkupSafe are build tools and are not distributed in the app.

Qt is copyright The Qt Company Ltd. and other contributors. The application uses replaceable Qt frameworks and plugins. The vendor's [Qt source notice](https://o3de-legal-prod.s3-us-west-2.amazonaws.com/LicenseConformance/Qt/Src.zip), [Qt 6.12.0 release source](https://download.qt.io/archive/qt/6.12/6.12.0/submodules/) and [Qt component notices](https://doc.qt.io/qt-6/licenses-used-in-qt.html) provide additional information. The app uses ad-hoc signing. After replacing frameworks or plugins, the local copy needs to be signed again for macOS to run it. No application license restriction is intended to prevent modification of these libraries or reverse engineering for debugging such modifications.

The source tree includes companion copies of [GPLv3](https://www.gnu.org/licenses/gpl-3.0.txt), [Boost 1.0](https://www.boost.org/LICENSE_1_0.txt) and the [SFMT license](https://github.com/MersenneTwister-Lab/SFMT/blob/master/LICENSE.txt). Other embedded notices are reproduced from the retained headers and source files.
