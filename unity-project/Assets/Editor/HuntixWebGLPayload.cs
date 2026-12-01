using System;
using System.IO;
using UnityEditor;
using UnityEditor.AddressableAssets;
using UnityEditor.AddressableAssets.Settings;
using UnityEditor.AddressableAssets.Settings.GroupSchemas;
using UnityEngine;

namespace Huntix.EditorTools
{
    /// <summary>
    /// Fase 6 — separa il pacco del venue stadio dal primo download WebGL senza
    /// toccare Android. I modelli del pack CC0 stanno storicamente in
    /// Assets/Resources: Unity li includerebbe sempre nel webgl.data insieme
    /// alle texture del mondo. Durante la sola build WebGL vengono spostati in
    /// una cartella fuori Resources (GUID invariati), pubblicati in un gruppo
    /// Addressables remoto e ripristinati a build finita.
    ///
    /// Nessun asset viene cancellato e nessun percorso Android cambia: il
    /// ripristino e' in finally, quindi sopravvive anche a una build fallita.
    /// </summary>
    public static class HuntixWebGLPayload
    {
        public const string ResourcesFolder = "Assets/Resources/EventVenues/stadium";
        public const string StagingFolder = "Assets/HuntixRemoteVenue/stadium";
        public const string GroupName = "Huntix WebGL Remoto";
        public const string Label = "venue_stadium";
        public const string RemoteBuildPath = "../build/webgl-remote/WebGL";
        public const string RemoteLoadPath = "remote/WebGL/";

        private static string _oldBuildPath;
        private static string _oldLoadPath;
        private static string _profileId;

        /// <summary>Prepara la build: sposta i prefab, configura il gruppo remoto
        /// e i path. Ritorna false se Addressables non e' disponibile (la build
        /// continua come prima, senza riduzione di payload).</summary>
        public static bool Prepare()
        {
            AddressableAssetSettings settings = AddressableAssetSettingsDefaultObject.Settings;
            if (settings == null)
            {
                Debug.LogWarning("[HuntixWebGLPayload] Addressables non configurato: payload invariato.");
                return false;
            }

            if (!AssetDatabase.IsValidFolder("Assets/HuntixRemoteVenue"))
                AssetDatabase.CreateFolder("Assets", "HuntixRemoteVenue");

            if (AssetDatabase.IsValidFolder(ResourcesFolder) &&
                !AssetDatabase.IsValidFolder(StagingFolder))
            {
                string error = AssetDatabase.MoveAsset(ResourcesFolder, StagingFolder);
                if (!string.IsNullOrEmpty(error))
                    throw new InvalidOperationException("Spostamento venue remoto fallito: " + error);
                Debug.Log("[HuntixWebGLPayload] modelli stadio fuori Resources per la build WebGL.");
            }

            AddressableAssetGroup group = EnsureGroup(settings);
            PopulateEntries(settings, group);

            _profileId = settings.activeProfileId;
            _oldBuildPath = settings.profileSettings.GetValueByName(_profileId, "Remote.BuildPath");
            _oldLoadPath = settings.profileSettings.GetValueByName(_profileId, "Remote.LoadPath");
            settings.profileSettings.SetValue(_profileId, "Remote.BuildPath", RemoteBuildPath);
            settings.profileSettings.SetValue(_profileId, "Remote.LoadPath", RemoteLoadPath);

            EditorUtility.SetDirty(settings);
            AssetDatabase.SaveAssets();
            Debug.Log("[HuntixWebGLPayload] gruppo remoto pronto: " + group.Name +
                      " → " + RemoteLoadPath);
            return true;
        }

        /// <summary>Ripristina lo stato precedente: cartella Resources, profilo
        /// e inclusione del gruppo. Chiamato sempre in finally da BuildWebGL.</summary>
        public static void Restore()
        {
            if (AssetDatabase.IsValidFolder(StagingFolder) &&
                !AssetDatabase.IsValidFolder(ResourcesFolder))
            {
                string error = AssetDatabase.MoveAsset(StagingFolder, ResourcesFolder);
                if (!string.IsNullOrEmpty(error))
                    Debug.LogError("[HuntixWebGLPayload] ripristino venue fallito: " + error);
                else
                    Debug.Log("[HuntixWebGLPayload] modelli stadio ripristinati in Resources.");
            }

            AddressableAssetSettings settings = AddressableAssetSettingsDefaultObject.Settings;
            if (settings != null)
            {
                if (!string.IsNullOrEmpty(_profileId))
                {
                    if (_oldBuildPath != null)
                        settings.profileSettings.SetValue(_profileId, "Remote.BuildPath", _oldBuildPath);
                    if (_oldLoadPath != null)
                        settings.profileSettings.SetValue(_profileId, "Remote.LoadPath", _oldLoadPath);
                }

                // Col gruppo disattivato le build Android non producono bundle
                // inutili: i prefab sono di nuovo in Resources e li include
                // esattamente come prima. La prossima build WebGL lo riattiva.
                AddressableAssetGroup group = settings.FindGroup(GroupName);
                if (group != null)
                {
                    var schema = group.GetSchema<BundledAssetGroupSchema>();
                    if (schema != null) schema.IncludeInBuild = false;
                }
                EditorUtility.SetDirty(settings);
                AssetDatabase.SaveAssets();
            }
            AssetDatabase.Refresh();
        }

        private static AddressableAssetGroup EnsureGroup(AddressableAssetSettings settings)
        {
            AddressableAssetGroup group = settings.FindGroup(GroupName);
            if (group == null)
            {
                group = settings.CreateGroup(GroupName, false, false, false, null,
                    typeof(BundledAssetGroupSchema), typeof(ContentUpdateGroupSchema));
            }

            BundledAssetGroupSchema schema = group.GetSchema<BundledAssetGroupSchema>();
            if (schema != null)
            {
                schema.BuildPath.SetVariableByName(settings, "Remote.BuildPath");
                schema.LoadPath.SetVariableByName(settings, "Remote.LoadPath");
                schema.Compression = BundledAssetGroupSchema.BundleCompressionMode.LZ4;
                schema.IncludeInBuild = true;
                schema.UseAssetBundleCache = true;
                schema.UseAssetBundleCrc = true;
            }
            if (!settings.GetLabels().Contains(Label)) settings.AddLabel(Label);
            return group;
        }

        private static void PopulateEntries(AddressableAssetSettings settings,
            AddressableAssetGroup group)
        {
            if (!AssetDatabase.IsValidFolder(StagingFolder)) return;
            // I pezzi dello stadio sono modelli FBX (t:Model), non prefab:
            // servono entrambi i filtri per non pubblicare un pacco vuoto.
            var guids = new System.Collections.Generic.List<string>();
            guids.AddRange(AssetDatabase.FindAssets("t:Model", new[] { StagingFolder }));
            guids.AddRange(AssetDatabase.FindAssets("t:Prefab", new[] { StagingFolder }));
            int count = 0;
            for (int i = 0; i < guids.Count; i++)
            {
                AddressableAssetEntry entry = settings.CreateOrMoveEntry(guids[i], group, false, false);
                if (entry == null) continue;
                string path = AssetDatabase.GUIDToAssetPath(guids[i]);
                entry.address = Label + "_" + Path.GetFileNameWithoutExtension(path);
                entry.SetLabel(Label, true, false, false);
                count++;
            }
            Debug.Log("[HuntixWebGLPayload] pezzi venue indirizzabili: " + count);
        }
    }
}
