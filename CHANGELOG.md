# Changelog

## [2.5.0](https://github.com/Forceh91/psyqo-madnight-engine/compare/v2.4.0...v2.5.0) (2027-01-02)


### Features

* **blender:** warn about what an advanced light costs ([#261](https://github.com/Forceh91/psyqo-madnight-engine/issues/261)) ([c9b21d6](https://github.com/Forceh91/psyqo-madnight-engine/commit/c9b21d68e34fc36815a996481f1a6a843788d40a))
* **level:** add support for point lights ([#262](https://github.com/Forceh91/psyqo-madnight-engine/issues/262)) ([ec1bc02](https://github.com/Forceh91/psyqo-madnight-engine/commit/ec1bc02522d505eaffda4b14ef3eb58eb1e83976))
* **lighting:** advanced point lights, lit at every corner of a face ([#257](https://github.com/Forceh91/psyqo-madnight-engine/issues/257)) ([0088e5c](https://github.com/Forceh91/psyqo-madnight-engine/commit/0088e5c451cd3dcc4c9dc58a08ce83d9e26620bb))
* **lod:** draw a LOD in one colour instead of with the texture ([#255](https://github.com/Forceh91/psyqo-madnight-engine/issues/255)) ([f380c82](https://github.com/Forceh91/psyqo-madnight-engine/commit/f380c826ad678de5cd78f97140fa1a0f9461b133))
* **tools:** point lights in the level file, from Blender ([#260](https://github.com/Forceh91/psyqo-madnight-engine/issues/260)) ([f1006dc](https://github.com/Forceh91/psyqo-madnight-engine/commit/f1006dc645d33a34b40df7aeb7ad54fbd9470a1f))


### Bug Fixes

* **lighting:** point lights work on objects close to them, and cost half as much ([#259](https://github.com/Forceh91/psyqo-madnight-engine/issues/259)) ([01150fe](https://github.com/Forceh91/psyqo-madnight-engine/commit/01150fe02e9643ebf163fd5d24242d1fd384b42d))

## [2.4.0](https://github.com/Forceh91/psyqo-madnight-engine/compare/v2.3.1...v2.4.0) (2027-01-01)


### Features

* add support for `LVL` files ([#246](https://github.com/Forceh91/psyqo-madnight-engine/issues/246)) ([addb5b4](https://github.com/Forceh91/psyqo-madnight-engine/commit/addb5b40c5df463a6c925aca5a25848b288028bc))
* **animation:** load animations into the memory they need, and keep files loaded ([#250](https://github.com/Forceh91/psyqo-madnight-engine/issues/250)) ([ca7bd51](https://github.com/Forceh91/psyqo-madnight-engine/commit/ca7bd51cb68267dd0682112a6592cc6acad4e347))
* **tools:** export a level from Blender as a list of game objects ([#242](https://github.com/Forceh91/psyqo-madnight-engine/issues/242)) ([fd1062d](https://github.com/Forceh91/psyqo-madnight-engine/commit/fd1062d65c922ea0de28c0942f9598dded212e76))
* **tools:** one Blender add-on with a Madnight tab ([#248](https://github.com/Forceh91/psyqo-madnight-engine/issues/248)) ([71708d8](https://github.com/Forceh91/psyqo-madnight-engine/commit/71708d8d03a1bf677b9ccb13eeb2334f156789ca))


### Bug Fixes

* **gameobject:** turn the collision box the same way as the mesh ([#243](https://github.com/Forceh91/psyqo-madnight-engine/issues/243)) ([4a8ef99](https://github.com/Forceh91/psyqo-madnight-engine/commit/4a8ef99f0380be8858f186734e7a1cbd534b1371))
* **particles:** draw 2D particles until they are all the way off screen ([#239](https://github.com/Forceh91/psyqo-madnight-engine/issues/239)) ([a051166](https://github.com/Forceh91/psyqo-madnight-engine/commit/a0511668defe6140adbec2432edcf48f7336ab61))
* **renderer:** crash in sub-division in debug builds ([#245](https://github.com/Forceh91/psyqo-madnight-engine/issues/245)) ([72b3b23](https://github.com/Forceh91/psyqo-madnight-engine/commit/72b3b2373c03a006707f03336684e44db2db5b8b))

## [2.3.1](https://github.com/Forceh91/psyqo-madnight-engine/compare/v2.3.0...v2.3.1) (2026-12-29)


### Bug Fixes

* **camera:** crashing on hardware when global ([#234](https://github.com/Forceh91/psyqo-madnight-engine/issues/234)) ([6d3d114](https://github.com/Forceh91/psyqo-madnight-engine/commit/6d3d1146ec02d4b859eee351bbc77de9e41adb60))
* **particles:** now switch to quads if texture scaling is required ([#232](https://github.com/Forceh91/psyqo-madnight-engine/issues/232)) ([b64cbef](https://github.com/Forceh91/psyqo-madnight-engine/commit/b64cbef197102ed02c52b333a2478e512ef23338))
* **textures:** count the UV offset of a texture in texels ([#237](https://github.com/Forceh91/psyqo-madnight-engine/issues/237)) ([57b2e5a](https://github.com/Forceh91/psyqo-madnight-engine/commit/57b2e5aa5ca65cb30f70d333ec450c99bdb183f2))

## [2.3.0](https://github.com/Forceh91/psyqo-madnight-engine/compare/v2.2.0...v2.3.0) (2026-12-29)


### Features

* **gameobject:** add support for lods ([#221](https://github.com/Forceh91/psyqo-madnight-engine/issues/221)) ([168327f](https://github.com/Forceh91/psyqo-madnight-engine/commit/168327ff66137f7cd35ccba38634f7d2fe907187))
* **tech-demo:** pillars with LODs ([#224](https://github.com/Forceh91/psyqo-madnight-engine/issues/224)) ([ee40d1c](https://github.com/Forceh91/psyqo-madnight-engine/commit/ee40d1cb036b150020f203b15dbd7992cbffa9dc))


### Bug Fixes

* **build:** make the build folder on Windows without an sh ([#222](https://github.com/Forceh91/psyqo-madnight-engine/issues/222)) ([f8085d4](https://github.com/Forceh91/psyqo-madnight-engine/commit/f8085d423beca5787406adbf85418628d1335d65))
* **render:** turn a game object before the camera, not after ([#227](https://github.com/Forceh91/psyqo-madnight-engine/issues/227)) ([754bfc1](https://github.com/Forceh91/psyqo-madnight-engine/commit/754bfc1e07f16ff98a040add16b85d8a4bfca9c3))
* **skeleton:** turn a bone before its parent, not after ([#229](https://github.com/Forceh91/psyqo-madnight-engine/issues/229)) ([b494832](https://github.com/Forceh91/psyqo-madnight-engine/commit/b494832cec30c6ea23f850782e82c35ab6ca08fb))
* **tools:** export the root bone the way the armature is turned ([#230](https://github.com/Forceh91/psyqo-madnight-engine/issues/230)) ([e0e2796](https://github.com/Forceh91/psyqo-madnight-engine/commit/e0e2796adbd44306ffc7605057daeb339ff32684))

## [2.2.0](https://github.com/Forceh91/psyqo-madnight-engine/compare/v2.1.0...v2.2.0) (2026-12-28)


### Features

* **animation:** let each game object play its own animation ([#220](https://github.com/Forceh91/psyqo-madnight-engine/issues/220)) ([a8fec95](https://github.com/Forceh91/psyqo-madnight-engine/commit/a8fec9508c718335d88e57a11a84319dee77c584))
* **controller:** let a game default pads to analog mode ([#216](https://github.com/Forceh91/psyqo-madnight-engine/issues/216)) ([5cb8dd5](https://github.com/Forceh91/psyqo-madnight-engine/commit/5cb8dd51a27d1acaa05158627273a979f60d2f8d))
* **templates:** add a Makefile for each example ([#205](https://github.com/Forceh91/psyqo-madnight-engine/issues/205)) ([5d0211d](https://github.com/Forceh91/psyqo-madnight-engine/commit/5d0211dbfd60f8965f9f4b2ab3535e934f1c4501))
* **templates:** add animated object template ([#213](https://github.com/Forceh91/psyqo-madnight-engine/issues/213)) ([37df59c](https://github.com/Forceh91/psyqo-madnight-engine/commit/37df59cc1337250499a24736434a35649037ea87))
* **templates:** add billboards/particles template ([#218](https://github.com/Forceh91/psyqo-madnight-engine/issues/218)) ([a258d0a](https://github.com/Forceh91/psyqo-madnight-engine/commit/a258d0a1e12769446aad9baec21d1070676da1a9))
* **templates:** add game object template ([#209](https://github.com/Forceh91/psyqo-madnight-engine/issues/209)) ([412a20c](https://github.com/Forceh91/psyqo-madnight-engine/commit/412a20ca6596b89fd263dbf11343a43f5c020fdc))
* **templates:** add hud/menu template ([#207](https://github.com/Forceh91/psyqo-madnight-engine/issues/207)) ([0048a99](https://github.com/Forceh91/psyqo-madnight-engine/commit/0048a9978bbb91db8f8ebd019445edaf621685a0))
* **tools:** make bootable discs from an asset directory ([#203](https://github.com/Forceh91/psyqo-madnight-engine/issues/203)) ([6e0771e](https://github.com/Forceh91/psyqo-madnight-engine/commit/6e0771e130b200d9409e6860a1ddfe46c184fa96))
* **ui:** text alignment and word wrap for HUD text and menu items ([#206](https://github.com/Forceh91/psyqo-madnight-engine/issues/206)) ([20f5811](https://github.com/Forceh91/psyqo-madnight-engine/commit/20f581184141945d85e35c398d9ea46632903731))


### Bug Fixes

* **camera:** keep looking at a close target ([#210](https://github.com/Forceh91/psyqo-madnight-engine/issues/210)) ([2448967](https://github.com/Forceh91/psyqo-madnight-engine/commit/24489672bd7b38ba5030b5856f2b0754af89f74c))
* **camera:** LookAt keeps the camera's angle in step ([#212](https://github.com/Forceh91/psyqo-madnight-engine/issues/212)) ([8beab80](https://github.com/Forceh91/psyqo-madnight-engine/commit/8beab80d3200d0baccc78747e2c6b2b7ae50cf6e))
* **render:** draw 2D particles whichever way the camera faces ([#217](https://github.com/Forceh91/psyqo-madnight-engine/issues/217)) ([d09e852](https://github.com/Forceh91/psyqo-madnight-engine/commit/d09e8529f1cd4421745564c4441b94af02249d89))

## [2.1.0](https://github.com/Forceh91/psyqo-madnight-engine/compare/v2.0.0...v2.1.0) (2026-12-25)


### Features

* **tech-demo:** add text labels in the world ([#196](https://github.com/Forceh91/psyqo-madnight-engine/issues/196)) ([bb4fe65](https://github.com/Forceh91/psyqo-madnight-engine/commit/bb4fe655813eba5825b1e5c878fcd33c2f55590e))
* **text:** add distance scaling ([#199](https://github.com/Forceh91/psyqo-madnight-engine/issues/199)) ([05cd947](https://github.com/Forceh91/psyqo-madnight-engine/commit/05cd9473ccb6614bd2fab5fe3b637a8d4df39a51))


### Bug Fixes

* **tools:** keep font glyphs off the texture page edge ([#198](https://github.com/Forceh91/psyqo-madnight-engine/issues/198)) ([afa892a](https://github.com/Forceh91/psyqo-madnight-engine/commit/afa892abe31c4409637024b1601fa2cd93b42784))

## [2.0.0](https://github.com/Forceh91/psyqo-madnight-engine/compare/v1.1.0...v2.0.0) (2026-12-24)


### ⚠ BREAKING CHANGES

* Renderer::SystemFont() returns FontBin* instead of psyqo::Font<100>*, and TextHUDElement::SetFont, MenuItem::SetFont and Menu::SetDefaultFont take FontBin*. renderer.hh no longer includes psyqo/font.hh. Replace chainprint/chainprintf with FontRenderer(font).Print/Printf, after Renderer::Render().

### Features

* add engine fonts ([#187](https://github.com/Forceh91/psyqo-madnight-engine/issues/187)) ([5f66c31](https://github.com/Forceh91/psyqo-madnight-engine/commit/5f66c310b68205d6cd09e314467b901d0172d351))
* **core:** raise game object and mesh pools to 500, particle emitters to 10 ([#178](https://github.com/Forceh91/psyqo-madnight-engine/issues/178)) ([67225ab](https://github.com/Forceh91/psyqo-madnight-engine/commit/67225ab9a2ad8450da319989740e6063852a40f7))
* draw every engine text path with FONTBIN fonts ([#188](https://github.com/Forceh91/psyqo-madnight-engine/issues/188)) ([79c12c6](https://github.com/Forceh91/psyqo-madnight-engine/commit/79c12c615c795de7f08a67531693b0eb53ec585e))
* **scenes:** SCENEBIN version 2 with a uint16_t file count ([#179](https://github.com/Forceh91/psyqo-madnight-engine/issues/179)) ([a413aeb](https://github.com/Forceh91/psyqo-madnight-engine/commit/a413aebfc1410570dcb3cb756e7e7938b9f14630))
* **tools:** add a Blender script that splits level meshes into chunks ([#175](https://github.com/Forceh91/psyqo-madnight-engine/issues/175)) ([0453d24](https://github.com/Forceh91/psyqo-madnight-engine/commit/0453d2445ee8d116d3e9cf6450291fb7994061bf))
* **tools:** add a font baker for proportional bitmap fonts ([#185](https://github.com/Forceh91/psyqo-madnight-engine/issues/185)) ([cfa7620](https://github.com/Forceh91/psyqo-madnight-engine/commit/cfa7620852326fd01bf9348f448f3cc1380ab725))
* **tools:** bake hand-drawn PNG glyph grids into FONTBINs ([#190](https://github.com/Forceh91/psyqo-madnight-engine/issues/190)) ([73bfbdc](https://github.com/Forceh91/psyqo-madnight-engine/commit/73bfbdca7ebfe7339964f798ed65ab85720208fa))
* **tools:** min wall height option, drop degenerate floor triangles ([#174](https://github.com/Forceh91/psyqo-madnight-engine/issues/174)) ([217340d](https://github.com/Forceh91/psyqo-madnight-engine/commit/217340d71aa781fa27715f244a31e31ddc411680))


### Bug Fixes

* **mesh:** take quad or tri from the vertex indices when reading uvs ([#186](https://github.com/Forceh91/psyqo-madnight-engine/issues/186)) ([235b165](https://github.com/Forceh91/psyqo-madnight-engine/commit/235b165591f1dfa31427e0f8d004f6b2b8ffccd9))
* **render:** sprites reading clut from wrong column when x isn't 0 ([#191](https://github.com/Forceh91/psyqo-madnight-engine/issues/191)) ([74c7a96](https://github.com/Forceh91/psyqo-madnight-engine/commit/74c7a96ae113c460ae7ea2f25ea6fb22309645f9))
* **render:** start with no active camera ([#194](https://github.com/Forceh91/psyqo-madnight-engine/issues/194)) ([a2f5532](https://github.com/Forceh91/psyqo-madnight-engine/commit/a2f5532aba09b4b72f074536ab3bbc256d1ef3e3))
* **tools:** pack font glyphs at an even u ([#192](https://github.com/Forceh91/psyqo-madnight-engine/issues/192)) ([b4e8241](https://github.com/Forceh91/psyqo-madnight-engine/commit/b4e82414940cf93180847c8d406f45a15bd3d06c))
* **tools:** tim_creator passes the quantized palette to Pillow as bytes ([#181](https://github.com/Forceh91/psyqo-madnight-engine/issues/181)) ([f871a85](https://github.com/Forceh91/psyqo-madnight-engine/commit/f871a85cac4acd750dd636a3338908ee25a887a4))

## [1.1.0](https://github.com/Forceh91/psyqo-madnight-engine/compare/v1.0.0...v1.1.0) (2026-11-18)


### Features

* **collision:** add a helper for potential colbin wall collisions ([#169](https://github.com/Forceh91/psyqo-madnight-engine/issues/169)) ([a325498](https://github.com/Forceh91/psyqo-madnight-engine/commit/a325498c257249d8c17e8d4b121cdd005d593f1f))
* **gameobject:** add `SetCollisionBox` to override the object's obb ([#166](https://github.com/Forceh91/psyqo-madnight-engine/issues/166)) ([baada97](https://github.com/Forceh91/psyqo-madnight-engine/commit/baada97f1967a93507863c9b25f12689b79cfaf4))
* **lighting:** add point lights ([#171](https://github.com/Forceh91/psyqo-madnight-engine/issues/171)) ([97c6425](https://github.com/Forceh91/psyqo-madnight-engine/commit/97c64256f4751aa4bc1e160127844575261a7570))
* **loader:** hard loads destroy billboards and emitters, scene teardown tests ([#157](https://github.com/Forceh91/psyqo-madnight-engine/issues/157)) ([7a97f86](https://github.com/Forceh91/psyqo-madnight-engine/commit/7a97f86b40524962353cbeec097ce5fa0d1b6c42))
* **tech-demo:** add two point lights, one travelling the hall ([#173](https://github.com/Forceh91/psyqo-madnight-engine/issues/173)) ([bbd9ea2](https://github.com/Forceh91/psyqo-madnight-engine/commit/bbd9ea262799a595d8a891f3cd4cf8b61e8b6304))
* **tech-demo:** collide the hero with the hall walls, check it in CI ([#163](https://github.com/Forceh91/psyqo-madnight-engine/issues/163)) ([b3b7ea9](https://github.com/Forceh91/psyqo-madnight-engine/commit/b3b7ea9d9c6be9c189aaf38577f577ce241f9ab8))
* **tools:** infer collision from scene meshes in blender_colbin.py ([#161](https://github.com/Forceh91/psyqo-madnight-engine/issues/161)) ([885db38](https://github.com/Forceh91/psyqo-madnight-engine/commit/885db38105d712e269b5e84395f8ebddd925d0f1))


### Bug Fixes

* **collision:** treat boxes that only touch as apart in IsSATCollision ([#162](https://github.com/Forceh91/psyqo-madnight-engine/issues/162)) ([2f897aa](https://github.com/Forceh91/psyqo-madnight-engine/commit/2f897aa920c10c7bb841b56188b019fb8e6d0360))
* **rand:** randInc bounds, circle spawn angle, rand comments ([#159](https://github.com/Forceh91/psyqo-madnight-engine/issues/159)) ([7360888](https://github.com/Forceh91/psyqo-madnight-engine/commit/736088879cacdc7cb1c4d84bcfe7ded88e5f648c))
* **raycast:** aim the camera ray where the camera looks, and return the nearest hit ([#168](https://github.com/Forceh91/psyqo-madnight-engine/issues/168)) ([66120fa](https://github.com/Forceh91/psyqo-madnight-engine/commit/66120fa819721d75f60ea880bcd45b4b16d9f299))
* **renderer:** fog 2D particles with advanced fog on ([#154](https://github.com/Forceh91/psyqo-madnight-engine/issues/154)) ([7991f6b](https://github.com/Forceh91/psyqo-madnight-engine/commit/7991f6b7bb63ccc872bd57a69733dd48b030af3e))
* **renderer:** set fog distances when fog is turned on after StartScene ([#155](https://github.com/Forceh91/psyqo-madnight-engine/issues/155)) ([88e09dd](https://github.com/Forceh91/psyqo-madnight-engine/commit/88e09dd7b38e3543705cd5ea16a4430deedc0d88))
* **tools:** obj-to-meshbin warns when faces have no normals ([#170](https://github.com/Forceh91/psyqo-madnight-engine/issues/170)) ([3b5645a](https://github.com/Forceh91/psyqo-madnight-engine/commit/3b5645ade612e425fb326fdc1bfd452889a7981b))

## [1.0.0](https://github.com/Forceh91/psyqo-madnight-engine/compare/v0.1.0...v1.0.0) (2026-11-10)


### ⚠ BREAKING CHANGES

* **renderer:** removed `NEAR_FOG_DISTANCE` and `FULL_FOG_DISTANCE` from `renderer.hh`
* **renderer:** applying camera position twice when rendering ([#121](https://github.com/Forceh91/psyqo-madnight-engine/issues/121))

### Features

* deprecate `atan2_fixed` in favour of `psyqo::atan2` ([#79](https://github.com/Forceh91/psyqo-madnight-engine/issues/79)) ([3f68c7e](https://github.com/Forceh91/psyqo-madnight-engine/commit/3f68c7e288959adfa3c7d975242202bae3be51ed))
* **memorycard:** add ability to just get the state of a card ([#130](https://github.com/Forceh91/psyqo-madnight-engine/issues/130)) ([88f682c](https://github.com/Forceh91/psyqo-madnight-engine/commit/88f682c56ba7e608b36a626827c38df4a63c0712))
* **memorycard:** add read/write calls so you don't have to care what a file system is ([#88](https://github.com/Forceh91/psyqo-madnight-engine/issues/88)) ([5d0bc89](https://github.com/Forceh91/psyqo-madnight-engine/commit/5d0bc89e5905943721f18585d1c024bd63800838))
* **memorycard:** adds some basic helper functions for mc access ([#84](https://github.com/Forceh91/psyqo-madnight-engine/issues/84)) ([5ce7a75](https://github.com/Forceh91/psyqo-madnight-engine/commit/5ce7a753f97e54f857fdd3d631cc94088902bf30))
* **particles:** allow for velocity spread, and particles inside radius ([#128](https://github.com/Forceh91/psyqo-madnight-engine/issues/128)) ([5853e8c](https://github.com/Forceh91/psyqo-madnight-engine/commit/5853e8cda558fee2a4e263d412f3a00931922eac))
* **renderer:** stop subdividing nodes that are small on screen ([#133](https://github.com/Forceh91/psyqo-madnight-engine/issues/133)) ([f09fdf8](https://github.com/Forceh91/psyqo-madnight-engine/commit/f09fdf8b519ab845ebf0deba652bda5777baba83))
* **tech-demo:** add a tech demo scene ([#109](https://github.com/Forceh91/psyqo-madnight-engine/issues/109)) ([cbc9892](https://github.com/Forceh91/psyqo-madnight-engine/commit/cbc9892c43e570636a49dadd4ab850745fc5d923))


### Bug Fixes

* `ONE_METRE` being the wrong scale (hopefully?) ([#92](https://github.com/Forceh91/psyqo-madnight-engine/issues/92)) ([362eebc](https://github.com/Forceh91/psyqo-madnight-engine/commit/362eebcc48ef44a297ad2621fb327b0f8edb4625))
* **animation:** recomputing offsets per vertex instead of once per bone ([#135](https://github.com/Forceh91/psyqo-madnight-engine/issues/135)) ([a805331](https://github.com/Forceh91/psyqo-madnight-engine/commit/a80533176f96745a3fa2fe16d26d51c3d92578ed))
* **bone/anim:** reading 2 bytes into 4 after the `Quaternion` change ([#113](https://github.com/Forceh91/psyqo-madnight-engine/issues/113)) ([0963ee8](https://github.com/Forceh91/psyqo-madnight-engine/commit/0963ee8e45c67ce42cbd14bfb640b3cbc3edad5f))
* **camera:** building a mirrored view for `LookAt` mode ([#123](https://github.com/Forceh91/psyqo-madnight-engine/issues/123)) ([5459da9](https://github.com/Forceh91/psyqo-madnight-engine/commit/5459da9c5ea8557ce303ad2136d704e941f8ced3))
* **gameobject:** not resetting flags on destroy ([#97](https://github.com/Forceh91/psyqo-madnight-engine/issues/97)) ([f9475ae](https://github.com/Forceh91/psyqo-madnight-engine/commit/f9475ae0c190760f622767f74dd1508d72c94ba0))
* **menu:** disabled menu items responding to input ([#82](https://github.com/Forceh91/psyqo-madnight-engine/issues/82)) ([8c9c559](https://github.com/Forceh91/psyqo-madnight-engine/commit/8c9c559aeba7a1649ec4afddee13fe8718c008cf))
* **mesh:** not advancing the `ptr` after loading the bounding sphere ([#118](https://github.com/Forceh91/psyqo-madnight-engine/issues/118)) ([fe3efa6](https://github.com/Forceh91/psyqo-madnight-engine/commit/fe3efa62269e16ae38f0f49ffe63cdd645780fb6))
* **modsound:** freeing data that is being used by `Mod_Load` ([#115](https://github.com/Forceh91/psyqo-madnight-engine/issues/115)) ([682c4bf](https://github.com/Forceh91/psyqo-madnight-engine/commit/682c4bf3db0edfbdaa82b8e0de1c0f9e20f06324))
* **modsound:** leaking a timer, not having a default volume ([#117](https://github.com/Forceh91/psyqo-madnight-engine/issues/117)) ([b8bc67a](https://github.com/Forceh91/psyqo-madnight-engine/commit/b8bc67a872dee1cdaa457bfd2fba823252082a85))
* **particles:** doing heavy operations per-frame ([#134](https://github.com/Forceh91/psyqo-madnight-engine/issues/134)) ([991279c](https://github.com/Forceh91/psyqo-madnight-engine/commit/991279c4152b1d6c9c12fcb3a6448d0a081627a0))
* **particles:** emitter not setting rotation matrix on `Init` ([#98](https://github.com/Forceh91/psyqo-madnight-engine/issues/98)) ([9844830](https://github.com/Forceh91/psyqo-madnight-engine/commit/9844830e85ddfe019c0d53a8fae923b34ee16223))
* **particles:** overflow on emitter spawn rate ([#127](https://github.com/Forceh91/psyqo-madnight-engine/issues/127)) ([d5998c5](https://github.com/Forceh91/psyqo-madnight-engine/commit/d5998c5348a321df65ba99c6be3499dac197c424))
* **particles:** slow particles not moving at short frame times, scratchpad layout ([#140](https://github.com/Forceh91/psyqo-madnight-engine/issues/140)) ([88ac228](https://github.com/Forceh91/psyqo-madnight-engine/commit/88ac228dde61993eece97341cc74d622c5dc586e))
* **particles:** using a sprite instead of rectangle when textured ([#119](https://github.com/Forceh91/psyqo-madnight-engine/issues/119)) ([afb537b](https://github.com/Forceh91/psyqo-madnight-engine/commit/afb537bf6c69a2c3f41373f20a3c0c5683dc7812))
* **raycast:** not taking into account object pos for meshed game objects ([#99](https://github.com/Forceh91/psyqo-madnight-engine/issues/99)) ([eb3d0f8](https://github.com/Forceh91/psyqo-madnight-engine/commit/eb3d0f84175e12e56dee3b2cc19f93741693b53c))
* **renderer:** applying camera position twice when rendering ([#121](https://github.com/Forceh91/psyqo-madnight-engine/issues/121)) ([c66bd9f](https://github.com/Forceh91/psyqo-madnight-engine/commit/c66bd9f8f061a9509876d69a3f5918895d52f20c))
* **renderer:** clobbering skinned mesh rotation when doing bone/vert math ([#120](https://github.com/Forceh91/psyqo-madnight-engine/issues/120)) ([14e318c](https://github.com/Forceh91/psyqo-madnight-engine/commit/14e318c350c541441db15b8b3a14b9f83b2270b4))
* **renderer:** improve the IsGameObjectVisible logic ([c2c7217](https://github.com/Forceh91/psyqo-madnight-engine/commit/c2c7217ba398106e986156b346168db108769eba))
* **renderer:** run the face loop on a RAM stack at -Os and -O0 ([#146](https://github.com/Forceh91/psyqo-madnight-engine/issues/146)) ([926a20f](https://github.com/Forceh91/psyqo-madnight-engine/commit/926a20fd4edd455700a4b1674919aff92c1f0250))
* **renderer:** wrapping ambient colours around when they were bright ([#90](https://github.com/Forceh91/psyqo-madnight-engine/issues/90)) ([5309571](https://github.com/Forceh91/psyqo-madnight-engine/commit/5309571bd69882a2c43c274297c4be54b5f23e9c))
* slerp, animation playback and `LerpAngle` cases left failing after [#75](https://github.com/Forceh91/psyqo-madnight-engine/issues/75) ([#86](https://github.com/Forceh91/psyqo-madnight-engine/issues/86)) ([f86be40](https://github.com/Forceh91/psyqo-madnight-engine/commit/f86be40e3a266b4cb624748d453b30fc1971a53a))
* **sound:** loading vag files into address 0 initially ([#116](https://github.com/Forceh91/psyqo-madnight-engine/issues/116)) ([e76df2d](https://github.com/Forceh91/psyqo-madnight-engine/commit/e76df2deeaab906c1e23d141d04c597a98b0e3ab))
* **tech-demo:** build at ReleaseFast by default ([#144](https://github.com/Forceh91/psyqo-madnight-engine/issues/144)) ([3755082](https://github.com/Forceh91/psyqo-madnight-engine/commit/37550821f54fa932871f6b234c169d03fc8f6399))


### Miscellaneous Chores

* **renderer:** removed `NEAR_FOG_DISTANCE` and `FULL_FOG_DISTANCE` from `renderer.hh` ([c2c7217](https://github.com/Forceh91/psyqo-madnight-engine/commit/c2c7217ba398106e986156b346168db108769eba))
