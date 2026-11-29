using System.IO;
using System.Text;
using UnityEditor;
using UnityEngine;

namespace Huntix.EditorTools
{
    /// <summary>Probe temporaneo: importa il kit CC0 e riporta materiali e bounds
    /// dei modelli usati dai prefab differenziati City Living.</summary>
    public static class CityLivingKitProbe
    {
        private const string Kit = "Assets/Resources/CityLiving/Kit/Models/";
        private const string Out = "/tmp/opencode/cityliving_probe.txt";

        [MenuItem("Huntix/City Living/Probe kit")]
        public static void Run()
        {
            AssetDatabase.Refresh(ImportAssetOptions.ForceUpdate);
            var sb = new StringBuilder();
            string[] names =
            {
                "Building_Small_1", "Building_Medium_2_001", "Building_Large_2",
                "Brick_Plain_1", "Brick_Plain_3", "Brick_Inset_Window",
                "Door_1", "Door_2", "DoorFrame_Wooden", "DoorFrame_Trim",
                "Metal_FirstFloor_Window", "Trim_FirstFloor_Window_001",
                "Roof_4x4", "Floor_4x4", "Prop_Planter_Single", "Prop_ACUnit",
                "Entrance_Concrete_2x1", "Stairs_Entrance_Concrete"
            };
            foreach (string n in names)
            {
                var go = AssetDatabase.LoadAssetAtPath<GameObject>(Kit + n + ".fbx");
                sb.Append(n).Append(" -> ").Append(go != null ? "OK" : "MANCANTE");
                if (go != null)
                {
                    var rs = go.GetComponentsInChildren<Renderer>(true);
                    Bounds b = new Bounds(go.transform.position, Vector3.zero);
                    for (int i = 0; i < rs.Length; i++)
                    {
                        var r = rs[i];
                        var mf = r.GetComponent<MeshFilter>();
                        if (mf != null && mf.sharedMesh != null)
                            b.Encapsulate(new Bounds(
                                r.transform.TransformPoint(mf.sharedMesh.bounds.center),
                                mf.sharedMesh.bounds.size));
                    }
                    sb.Append(" renderer=").Append(rs.Length)
                      .Append(" size=").Append(b.size.ToString("F2"))
                      .Append(" center=").Append(b.center.ToString("F2"));
                    for (int i = 0; i < rs.Length && i < 6; i++)
                    {
                        sb.Append(" [").Append(rs[i].name).Append(':');
                        foreach (var m in rs[i].sharedMaterials)
                            sb.Append(m != null ? m.name : "null").Append(',');
                        sb.Append(']');
                    }
                }
                sb.AppendLine();
            }
            File.WriteAllText(Out, sb.ToString());
            Debug.Log("[CityLivingProbe] report scritto in " + Out);
        }
    }
}
