using System;
using System.IO;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.AI;

namespace Huntix.EditorTools
{
    public static class HuntixBuild
    {
        public const string AndroidPackage = "com.intelligame.huntix";

        public static void ConfigureAndExport()
        {
            BakeIndoorNavMesh();
            ConfigurePlayerSettings();
            ExportAndroidGradleProject();
        }

        /// <summary>
        /// Bake NavMesh nella scena Indoor.unity (Editor-only).
        /// Segna il Floor come Navigation Static e bakes il NavMesh
        /// così gli NPC indoor possono pattugliare. A runtime IndoorManager.BuildRuntimeNavMesh()
        /// ricostruisce il NavMesh includendo le pareti create dinamicamente da StoreBuilder.
        /// </summary>
        private static void BakeIndoorNavMesh()
        {
            const string scenePath = "Assets/Scenes/Indoor.unity";
            var scene = EditorSceneManager.OpenScene(scenePath, OpenSceneMode.Single);
            if (!scene.isLoaded)
            {
                Debug.LogWarning("[HuntixBuild] Impossibile aprire Indoor.unity per NavMesh bake");
                return;
            }

            bool bakedAny = false;

            var floor = GameObject.Find("Floor");
            if (floor != null)
            {
                var flags = GameObjectUtility.GetStaticEditorFlags(floor);
                flags |= StaticEditorFlags.NavigationStatic;
                flags |= StaticEditorFlags.LightmapStatic;
                GameObjectUtility.SetStaticEditorFlags(floor, flags);
                bakedAny = true;
            }

            if (bakedAny)
            {
                UnityEditor.AI.NavMeshBuilder.BuildNavMesh();
                EditorSceneManager.SaveScene(scene, scenePath);
                Debug.Log("[HuntixBuild] NavMesh baked in Indoor.unity");
            }
        }

        public static void ConfigurePlayerSettings()
        {
            PlayerSettings.companyName = "IntelliGame";
            PlayerSettings.productName = "Huntix";
            PlayerSettings.SetApplicationIdentifier(NamedBuildTarget.Android, AndroidPackage);
            PlayerSettings.SetScriptingBackend(NamedBuildTarget.Android, ScriptingImplementation.IL2CPP);
            PlayerSettings.Android.targetArchitectures = AndroidArchitecture.ARM64;
            PlayerSettings.Android.minSdkVersion = AndroidSdkVersions.AndroidApiLevel29;
            PlayerSettings.Android.targetSdkVersion = AndroidSdkVersions.AndroidApiLevel34;
            PlayerSettings.bundleVersion = "1.0.0";
            PlayerSettings.Android.bundleVersionCode = 1;
            PlayerSettings.Android.renderOutsideSafeArea = true;
            PlayerSettings.gcIncremental = false;

            string[] scenes = {
                "Assets/Scenes/Menu.unity",
                "Assets/Scenes/Outdoor.unity",
                "Assets/Scenes/Indoor.unity",
                "Assets/ThirdParty/LaughLittleLamb/Scenes/Preload.unity",
                "Assets/ThirdParty/ARDice/Scenes/MainScene.unity",
                "Assets/Scenes/Room.unity",
                "Assets/City/Scenes/City.unity",
                "Assets/City/Scenes/InfernoScene.unity",
                "Assets/City/Scenes/PurgatorioScene.unity",
                "Assets/City/Scenes/ParadisoScene.unity"
            };
            EditorBuildSettings.scenes = Array.ConvertAll(scenes, s => new EditorBuildSettingsScene(s, true));

            EditorUserBuildSettings.androidBuildSystem = AndroidBuildSystem.Gradle;
            EditorUserBuildSettings.exportAsGoogleAndroidProject = true;
            EditorUserBuildSettings.buildAppBundle = false;
            EditorUserBuildSettings.androidBuildSubtarget = MobileTextureSubtarget.ETC2;

            AssetDatabase.SaveAssets();
            Debug.Log("[HuntixBuild] PlayerSettings configurati: " + AndroidPackage);
        }

        public static void ExportAndroidGradleProject()
        {
            // Batchmode: allinea l'asset database ai file aggiunti/cancellati
            // fuori dall'editor prima di compilare (evita CS2001 su file rimossi).
            AssetDatabase.Refresh();

            // Genera il prefabbricato CC0 dello switch negozi PRIMA del
            // BuildPlayer: cosi' finisce nell'AAR e resta versionato nel repo.
            // build_release.sh chiama proprio questo metodo (non ConfigureAndExport).
            ShopPrefabSetup.EnsurePrefab();

            // Casa visitabile OSM: prefabResources con slot normalizzati e
            // nascondigli uova. Generato qui così l'AAR contiene sempre il
            // layout coerente con VisitInteriorRegistry/Decorator.
            HousePrefabSetup.EnsurePrefab();

            ConfigurePlayerSettings();

            // Path relativo al progetto: dobbiamo esportare in "<repo>/unity-export.gradle"
            // perché build_release.sh si aspetta proprio questo nome. Unity usa locationPathName
            // così comé (NON aggiunge .gradle), quindi lo passiamo esplicitamente.
            string rootDir = Directory.GetParent(Directory.GetParent(Application.dataPath).FullName).FullName;
            string exportBase = Path.Combine(rootDir, "unity-export");
            string exportDir = exportBase + ".gradle"; // dir reale che Unity crea
            // Mandato §14: nessuna cancellazione dell'export. Il vecchio
            // Directory.Delete gettava via la cache IL2CPP/Gradle a ogni
            // rebuild; Unity sovrascrive i file generati e il build resta
            // incrementale. Nessun file sorgente o asset viene rimosso.

            string[] scenes = Array.ConvertAll(EditorBuildSettings.scenes, s => s.path);

            // ── Decorazioni Cute: collega i prefab Cute all'IndoorManager ──
            // (caricamento runtime senza Resources.Load).
            CuteAssetsSetup.Populate();

            // ── Registry asset Kenney: collega i modelli FBX al GameManager ──
            // (caricamento runtime senza Resources.Load).
            KenneyAssetsSetup.Populate();

            // ── Registry asset Kenney City Kit: strade/edifici/arredo urbano ──
            CityKitAssetsSetup.Populate();

            // ── Registry texture PBR CC0: modalita' cinematografica ──
            CinematicAssetsSetup.Populate();

            // ── Modelli grezzi Kenney CC0 (lampioni/props stradali) ──
            CinematicRawAssetsSetup.Populate();

            // ── Addressables (Laugh Little Lamb) ──────────────────────────────
            // Builda il contenuto addressable (scene di menu/livello e i 6 prefab
            // dei livelli) PRIMA del BuildPlayer, così i bundle finiscono dentro
            // StreamingAssets del gradle project esportato (cartella Data/StreamingAssets).
            BuildAddressablesContent();

            BuildPlayerOptions options = new BuildPlayerOptions
            {
                scenes = scenes,
                locationPathName = exportDir,
                target = BuildTarget.Android,
                options = BuildOptions.AcceptExternalModificationsToPlayer
            };

             BuildReport report = BuildPipeline.BuildPlayer(options);
             if (report.summary.result != BuildResult.Succeeded)
             {
                 throw new InvalidOperationException("Export gradle project fallito: " + report.summary.result);
             }

             EnsureUnityLibraryStrings(exportDir);

             Debug.Log("[HuntixBuild] Gradle project esportato in: " + exportDir);
        }

        // ── Addressables (Laugh Little Lamb) ──────────────────────────────
        // Se il pacchetto Addressables è installato (e quindi il progetto importato
        // ha contenuti addressable), ne costruisce il contenuto prima del BuildPlayer.
        // Il check è a runtime sull'assembly (niente define custom necessaria).
        private static void BuildAddressablesContent()
        {
            if (System.Reflection.Assembly.Load("Unity.Addressables.Editor") == null)
            {
                Debug.Log("[HuntixBuild] Addressables non installato, salto content build.");
                return;
            }
            var settings = UnityEditor.AddressableAssets.AddressableAssetSettingsDefaultObject.Settings;
            if (settings == null)
            {
                Debug.LogWarning("[HuntixBuild] AddressableAssetSettings non trovato, salto content build.");
                return;
            }
            Debug.Log("[HuntixBuild] Avvio Addressables content build...");
            UnityEditor.AddressableAssets.Settings.AddressableAssetSettings.BuildPlayerContent(out var result);
            if (!string.IsNullOrEmpty(result.Error))
            {
                throw new InvalidOperationException("Addressables content build fallita: " + result.Error);
            }
            Debug.Log("[HuntixBuild] Addressables content build completata.");
        }

        /// <summary>
        /// Build WebGL dello STESSO progetto Unity usato per Android: nessuna
        /// copia di scene, script o UI. Le scene sono quelle già configurate per
        /// Android (un solo universo, Mandato §2). L'output va in build/webgl,
        /// fuori dal repository (artefatto generato).
        /// Richiede il modulo WebGL Support per questa versione di Unity.
        /// </summary>
        public static void BuildWebGL()
        {
            AssetDatabase.Refresh();

            // Stessi setup additivi dell'export Android: i registry e i prefab
            // generati devono esistere anche nella build browser.
            ShopPrefabSetup.EnsurePrefab();
            HousePrefabSetup.EnsurePrefab();
            CuteAssetsSetup.Populate();
            KenneyAssetsSetup.Populate();
            CityKitAssetsSetup.Populate();
            CinematicAssetsSetup.Populate();
            CinematicRawAssetsSetup.Populate();

            PlayerSettings.companyName = "IntelliGame";
            PlayerSettings.productName = "Huntix";
            PlayerSettings.SetApplicationIdentifier(NamedBuildTarget.WebGL, AndroidPackage);
            PlayerSettings.SetScriptingBackend(NamedBuildTarget.WebGL, ScriptingImplementation.IL2CPP);
            PlayerSettings.WebGL.compressionFormat = WebGLCompressionFormat.Gzip;
            // decompressionFallback: il browser scompatta da solo, quindi la
            // build gira anche su un semplice server statico senza header ad hoc.
            PlayerSettings.WebGL.decompressionFallback = true;
            PlayerSettings.WebGL.dataCaching = true;
            PlayerSettings.gcIncremental = false;

            string[] scenes = {
                "Assets/Scenes/Menu.unity",
                "Assets/Scenes/Outdoor.unity",
                "Assets/Scenes/Indoor.unity",
                "Assets/ThirdParty/LaughLittleLamb/Scenes/Preload.unity",
                "Assets/ThirdParty/ARDice/Scenes/MainScene.unity",
                "Assets/Scenes/Room.unity",
                "Assets/City/Scenes/City.unity",
                "Assets/City/Scenes/InfernoScene.unity",
                "Assets/City/Scenes/PurgatorioScene.unity",
                "Assets/City/Scenes/ParadisoScene.unity"
            };
            EditorBuildSettings.scenes = Array.ConvertAll(scenes, s => new EditorBuildSettingsScene(s, true));

            // Il target va attivato PRIMA del content build degli Addressables:
            // i bundle sono specifici della piattaforma.
            if (EditorUserBuildSettings.activeBuildTarget != BuildTarget.WebGL)
            {
                if (!EditorUserBuildSettings.SwitchActiveBuildTarget(BuildTargetGroup.WebGL, BuildTarget.WebGL))
                    throw new InvalidOperationException("Switch a WebGL non riuscito.");
            }
            // Fase 6: i prefab del venue escono da Resources solo per questa
            // build e il gruppo remoto viene pubblicato in build/webgl-remote.
            // Il ripristino e' in finally: Android ritrova sempre i file
            // originali, anche se la build si interrompe.
            HuntixWebGLPayload.Prepare();
            try
            {
                BuildAddressablesContent();

                string rootDir = Directory.GetParent(Directory.GetParent(Application.dataPath).FullName).FullName;
                string outDir = Path.Combine(rootDir, "build", "webgl");
                Directory.CreateDirectory(outDir);

                BuildPlayerOptions options = new BuildPlayerOptions
                {
                    scenes = scenes,
                    locationPathName = outDir,
                    target = BuildTarget.WebGL,
                    options = BuildOptions.None
                };

                // Il .jslib del bridge (Assets/Plugins/WebGL) espone funzioni JS che
                // IL2CPP deve chiamare come simboli diretti: su WebGL la risoluzione
                // dinamica passa da __dlsym_js, che ritorna sempre 0. Il define
                // "FORCE_PINVOKE___Internal___INTERNAL" (nome libreria "__Internal__")
                // abilita la chiamata diretta e fa includere le funzioni al linker.
                // Nessun altro P/Invoke del progetto usa "__Internal__": il define e'
                // quindi inoffensivo e viene ripristinato subito dopo la build.
                const string pinvokeDefine = "--additional-defines=FORCE_PINVOKE___Internal___INTERNAL";
                string previousIl2CppArgs = PlayerSettings.GetAdditionalIl2CppArgs() ?? "";
                string buildIl2CppArgs = previousIl2CppArgs.Contains(pinvokeDefine)
                    ? previousIl2CppArgs
                    : (string.IsNullOrEmpty(previousIl2CppArgs)
                        ? pinvokeDefine
                        : previousIl2CppArgs + " " + pinvokeDefine);
                PlayerSettings.SetAdditionalIl2CppArgs(buildIl2CppArgs);

                try
                {
                    BuildReport report = BuildPipeline.BuildPlayer(options);
                    if (report.summary.result != BuildResult.Succeeded)
                        throw new InvalidOperationException("Build WebGL fallita: " + report.summary.result);
                }
                finally
                {
                    PlayerSettings.SetAdditionalIl2CppArgs(previousIl2CppArgs);
                }

                Debug.Log("[HuntixBuild] WebGL pronto in: " + outDir);
            }
            finally
            {
                HuntixWebGLPayload.Restore();
            }
        }

        // Unity 2022.3 non genera strings.xml in unityLibrary quando l'evento
        // androidProjectConfiguration fallisce. Lo creiamo noi per evitare
        // errori AAPT (resource string/app_name not found) durante la build.
        private static void EnsureUnityLibraryStrings(string exportDir)
        {
            string resValuesDir = Path.Combine(exportDir, "unityLibrary", "src", "main", "res", "values");
            string stringsXmlPath = Path.Combine(resValuesDir, "strings.xml");
            if (File.Exists(stringsXmlPath))
            {
                Debug.Log("[HuntixBuild] strings.xml già presente, salto.");
                return;
            }
            Directory.CreateDirectory(resValuesDir);
            string appName = PlayerSettings.productName;
            string content =
                "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n" +
                "<resources>\n" +
                "  <string name=\"app_name\">" + appName + "</string>\n" +
                "</resources>\n";
            File.WriteAllText(stringsXmlPath, content);
            Debug.Log("[HuntixBuild] Generato strings.xml (app_name=" + appName + ") in: " + stringsXmlPath);
        }
    }
}
