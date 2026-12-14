package com.intelligame.huntix.ui

import android.content.Intent
import android.graphics.*
import android.graphics.drawable.GradientDrawable
import android.view.*
import android.widget.*
import com.intelligame.huntix.LocationBadge
import com.intelligame.huntix.PlayerCharacterAssets
import com.intelligame.huntix.PlayerProfileManager
import com.intelligame.huntix.managers.MiniGameManager
import com.intelligame.huntix.managers.SavedManager
import com.intelligame.huntix.managers.GlobalAreas

// ── TAB 0: PROFILO ────────────────────────────────────────────
internal fun PlayerProfileActivity.buildProfileTab(root: LinearLayout) {
    val p = PlayerProfileManager.myProfile

    val avatarEmoji = when (p?.equippedAvatarFrameId) {
        "chick"   -> "🐥"; "dragon"  -> "🐲"; "phoenix" -> "🦅"
        "unicorn" -> "🦄"; "bunny"   -> "🐰"; else      -> "🥚"
    }

    // Avatar card
    root.addView(LinearLayout(this).apply {
        orientation = LinearLayout.VERTICAL; gravity = Gravity.CENTER
        background = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE; cornerRadius = dp(20).toFloat()
            colors = intArrayOf(Color.parseColor("#1A0A4A"), Color.parseColor("#0A1A4A"))
            gradientType = GradientDrawable.LINEAR_GRADIENT
            orientation = GradientDrawable.Orientation.TL_BR
            setStroke(dp(2), Color.parseColor("#5C35CC"))
        }
        setPadding(dp(24), dp(28), dp(24), dp(28))
        layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
            LinearLayout.LayoutParams.WRAP_CONTENT).also { it.bottomMargin = dp(16) }

        addView(tv(avatarEmoji, 72f, Color.WHITE, Gravity.CENTER))
        addView(tv(p?.name ?: "Giocatore", 24f, Color.WHITE, Gravity.CENTER, true)
            .also { it.setPadding(0, dp(10), 0, dp(4)) })
        addView(tv(p?.title ?: "🐣 Principiante", 15f, Color.parseColor("#D8B4FE"), Gravity.CENTER))
        if (p?.equippedTitleId?.isNotEmpty() == true && p.equippedTitleId != "title_default") {
            addView(tv("\"${p.equippedTitleId}\"", 12f, Color.parseColor("#FFD700"), Gravity.CENTER)
                .also { it.setPadding(0, dp(4), 0, 0) })
        }
    })

    // Info card
    val curYear = java.util.Calendar.getInstance().get(java.util.Calendar.YEAR)
    val charAge = ((curYear - (p?.birthYear ?: curYear))).coerceAtLeast(0)
    root.addView(sectionCard("#0D1030", "#5C35CC") {
        addView(rowText("🆔 ID Giocatore", p?.playerId?.take(12) ?: "—", "#C4B5FD", "#CCBBFF"))
        addView(rowText("👤 Età reale",    "${p?.realAge ?: "—"}",        "#C4B5FD", "#FFFFFF"))
        addView(rowText("🎮 Età personaggio", "${charAge} anni",          "#C4B5FD", "#FFFFFF"))
        addView(rowText("⚧ Sesso",         genderLabel(p?.playerGender),  "#C4B5FD", "#FFFFFF"))
        addView(rowText("⭐ Livello",       "${p?.level ?: 1}",            "#C4B5FD", "#FFFFFF"))
        addView(rowText("💪 Forza",         "${p?.strength ?: 0}",         "#C4B5FD", "#FFFFFF"))
        addView(rowText("⚡ Energia",       "${p?.energy ?: 100} / 100",   "#C4B5FD", "#FFFFFF"))
        addView(rowText("🏋️ Allenamenti",   "${p?.gymTrainings ?: 0}",     "#C4B5FD", "#CCBBFF"))
        addView(rowText("📅 Giorni login",  "${p?.totalLoginDays ?: 0}",   "#C4B5FD", "#CCBBFF"))
    })

    // Nota età fittizia
    root.addView(sectionCard("#1A1A2E", "#5C35CC") {
        addView(tv("ℹ️ Nota sull'età", 14f, Color.parseColor("#C4B5FD"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(6)) })
        addView(tv("L'età del personaggio è fittizia e serve per le meccaniche di gioco (crescita, famiglia, adozioni). Non corrisponde all'età reale del giocatore.", 11f, Color.parseColor("#8A8AD0"), Gravity.START))
    })

    // ── Crescita del personaggio (mirror Unity via GrowthStateSync) ──
    root.addView(buildGrowthCard())

    // Personalizzazione
    root.addView(sectionCard("#1A0A30", "#7B1FA2") {
        addView(tv("🎨 Personalizzazione", 15f, Color.parseColor("#D8B4FE"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        addView(rowText("🖼️ Frame avatar",  p?.equippedAvatarFrameId ?: "default", "#A855F7", "#E1BEE7"))
        addView(rowText("🎭 Skin uovo",     p?.equippedEggSkinId ?: "default",     "#A855F7", "#E1BEE7"))
        addView(rowText("🗺️ Tema mappa",    p?.equippedMapThemeId ?: "default",    "#A855F7", "#E1BEE7"))
    })

    // ── Personaggio condiviso ────────────────────────────────────
    val cityChars = listOf(
        Triple("remy",            "🐀 Remy",       "Il personaggio principale di Huntix"),
        Triple("humanMaleA",     "🧍‍♂️ Uomo",      "Il personaggio standard di Huntix City"),
        Triple("humanFemaleA",   "🧍‍♀️ Donna",    "Il personaggio standard di Huntix City"),
        Triple("zombieMaleA",    "🧟‍♂️ Zombie M", "Versione zombie del personaggio"),
        Triple("zombieFemaleA",  "🧟‍♀️ Zombie F", "Versione zombie del personaggio")
    )
    val currentCityChar = PlayerCharacterAssets.selectedId(this, p?.cityCharacterId)

    root.addView(sectionCard("#001520", "#00BCD4") {
        addView(tv("🧍 Personaggio", 15f, Color.parseColor("#4DD0E1"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(4)) })
        addView(tv("La scelta viene sincronizzata tra Home, MiCittà e modalità AR.",
            12f, Color.parseColor("#B2EBF2"), Gravity.START)
            .also { it.setPadding(0, 0, 0, dp(8)) })

        for ((id, label, desc) in cityChars) {
            val selected = id == currentCityChar
            addView(LinearLayout(this@buildProfileTab).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                background = GradientDrawable().apply {
                    shape = GradientDrawable.RECTANGLE; cornerRadius = dp(10).toFloat()
                    setColor(Color.parseColor(if (selected) "#0A3D4A" else "#101826"))
                    setStroke(dp(1), Color.parseColor(if (selected) "#00E5FF" else "#26323F"))
                }
                setPadding(dp(12), dp(8), dp(12), dp(8))
                layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT).also { it.bottomMargin = dp(6) }

                addView(tv(label, 14f, Color.WHITE, Gravity.START, true).also {
                    it.layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
                })
                addView(tv(desc, 10f, Color.parseColor("#78909C"), Gravity.END))

                if (selected) {
                    addView(tv("✓ In uso", 12f, Color.parseColor("#00E5FF"), Gravity.END, true)
                        .also { it.setPadding(dp(8), 0, 0, 0) })
                } else {
                    val c = this@buildProfileTab
                    addView(Button(c).apply {
                        text = "Usa"; textSize = 12f; setTextColor(Color.WHITE)
                        background = GradientDrawable().apply {
                            shape = GradientDrawable.RECTANGLE; cornerRadius = dp(20).toFloat()
                            setColor(Color.parseColor("#00838F"))
                        }
                        layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, dp(34))
                            .also { it.marginStart = dp(8) }
                        setOnClickListener {
                            PlayerProfileManager.updateCityCharacter(id, c,
                                onComplete = {
                                    android.widget.Toast.makeText(c,
                                        "✅ Personaggio aggiornato: $label",
                                        android.widget.Toast.LENGTH_SHORT).show()
                                    c.recreate()
                                },
                                onError = { err ->
                                    android.widget.Toast.makeText(c, "⚠️ $err",
                                        android.widget.Toast.LENGTH_SHORT).show()
                                })
                        }
                    })
                }
            })
        }
    })

    // ── Pet di compagnia per la città (kit Kenney cube-pets) ──────
    val pets = listOf(
        Triple("none",     "🚫 Nessun pet", "Disattiva il pet di compagnia"),
        Triple("dog",      "🐶 Cane",       "Il fedele compagno a quattro zampe"),
        Triple("cat",      "🐱 Gatto",      "Il felino che ti segue ovunque"),
        Triple("bunny",    "🐰 Coniglio",   "Salterino e simpatico"),
        Triple("fox",      "🦊 Volpe",      "Svelta e astuta"),
        Triple("panda",    "🐼 Panda",      "Bianco e nero, delizioso"),
        Triple("koala",    "🐨 Koala",      "Lento ma adorabile"),
        Triple("penguin",  "🐧 Pinguino",   "Ondeggia dietro di te"),
        Triple("chick",    "🐥 Pulcino",    "Piccolo e coccoloso"),
        Triple("pig",      "🐷 Maialino",   "Rosa e paffuto"),
        Triple("deer",     "🦌 Cervo",      "Elegante nel bosco"),
        Triple("tiger",    "🐯 Tigre",      "Fiero e possente"),
        Triple("lion",     "🦁 Leone",      "Il re della savana"),
        Triple("elephant", "🐘 Elefante",   "Grande e bonario"),
        Triple("monkey",   "🐵 Scimmia",    "Giocosa e vivace"),
        Triple("beaver",   "🦫 Castoro",    "Ingegnoso costruttore"),
        Triple("crab",     "🦀 Granchio",   "Cammina di lato con te")
    )
    val currentPet = p?.petCharacterId?.takeIf { it.isNotBlank() } ?: "none"

    root.addView(sectionCard("#001B26", "#00E5A0") {
        addView(tv("🐾 Pet di Compagnia", 15f, Color.parseColor("#7CF5C8"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(4)) })
        addView(tv("Il tuo pet ti seguirà ovunque in Mia Città!",
            12f, Color.parseColor("#B2DFDB"), Gravity.START)
            .also { it.setPadding(0, 0, 0, dp(8)) })

        for ((id, label, desc) in pets) {
            val selected = id == currentPet
            addView(LinearLayout(this@buildProfileTab).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                background = GradientDrawable().apply {
                    shape = GradientDrawable.RECTANGLE; cornerRadius = dp(10).toFloat()
                    setColor(Color.parseColor(if (selected) "#0A4A3D" else "#0E1A22"))
                    setStroke(dp(1), Color.parseColor(if (selected) "#00E5A0" else "#2A3B44"))
                }
                setPadding(dp(12), dp(8), dp(12), dp(8))
                layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT).also { it.bottomMargin = dp(6) }

                addView(tv(label, 14f, Color.WHITE, Gravity.START, true).also {
                    it.layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
                })
                addView(tv(desc, 10f, Color.parseColor("#80CBC4"), Gravity.END))

                if (selected) {
                    addView(tv("✓ In uso", 12f, Color.parseColor("#00E5A0"), Gravity.END, true)
                        .also { it.setPadding(dp(8), 0, 0, 0) })
                } else {
                    val c = this@buildProfileTab
                    addView(Button(c).apply {
                        text = "Usa"; textSize = 12f; setTextColor(Color.WHITE)
                        background = GradientDrawable().apply {
                            shape = GradientDrawable.RECTANGLE; cornerRadius = dp(20).toFloat()
                            setColor(Color.parseColor("#00875F"))
                        }
                        layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, dp(34))
                            .also { it.marginStart = dp(8) }
                        setOnClickListener {
                            PlayerProfileManager.updatePetCharacter(id, c) {
                                android.widget.Toast.makeText(c,
                                    "✅ Pet aggiornato: $label",
                                    android.widget.Toast.LENGTH_SHORT).show()
                                c.recreate()
                            }
                        }
                    })
                }
            })
        }
    })

    // ── Posizione GPS ──
    val hasGps = p != null && (Math.abs(p.gpsLat) > 0.001 || Math.abs(p.gpsLng) > 0.001)
    root.addView(sectionCard("#1A0A00", "#FF9800") {
        addView(tv("📍 Posizione GPS", 15f, Color.parseColor("#FFB74D"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        if (hasGps) {
            addView(rowText("Latitudine",  String.format("%.5f", p?.gpsLat ?: 0.0), "#FF9800", "#FFFFFF"))
            addView(rowText("Longitudine", String.format("%.5f", p?.gpsLng ?: 0.0), "#FF9800", "#FFFFFF"))
        } else {
            addView(tv("Nessuna posizione GPS impostata", 12f, Color.parseColor("#9999CC"), Gravity.START))
        }
        addView(Button(this@buildProfileTab).apply {
            text = "📍 Modifica posizione GPS"; textSize = 13f; setTextColor(Color.WHITE)
            background = GradientDrawable().apply {
                shape = GradientDrawable.RECTANGLE; cornerRadius = dp(20).toFloat()
                setColor(Color.parseColor("#E65100"))
            }
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(40)).also { it.topMargin = dp(8) }
            setOnClickListener { showGpsEditDialog() }
        })
    })

    // Team
    if (p?.teamId?.isNotEmpty() == true) {
        root.addView(sectionCard("#001A10", "#00FF88") {
            addView(rowText("🛡️ Squadra", p.teamId, "#00FF88", "#FFFFFF"))
        })
    }
}

// ── TAB 1: XP / LIVELLO ───────────────────────────────────────
internal fun PlayerProfileActivity.buildXpTab(root: LinearLayout) {
    val p = PlayerProfileManager.myProfile

    root.addView(sectionCard("#001830", "#00B4FF") {
        addView(tv("⭐ Punti Esperienza", 16f, Color.parseColor("#66CCFF"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(12)) })

        val level    = p?.level ?: 1
        val xpTotal  = p?.xp ?: 0L
        val xpIn     = p?.xpProgressInLevel ?: 0L
        val xpNext   = p?.xpNeededForNextLevel ?: 150L
        val progress = (p?.levelProgressPercent ?: 0).coerceIn(0, 100)

        addView(rowText("🏅 Livello attuale",  "$level",        "#42A5F5", "#FFFFFF"))
        addView(rowText("🔮 XP totale",        "$xpTotal XP",   "#42A5F5", "#90CAF9"))
        addView(rowText("📅 XP questa settimana", "${p?.weeklyXp ?: 0L} XP", "#42A5F5", "#90CAF9"))
        addView(spacer(dp(8)))

        // XP bar
        addView(tv("Progressione verso livello ${level + 1}", 12f,
            Color.parseColor("#9999CC"), Gravity.START).also { it.setPadding(0, 0, 0, dp(4)) })
        addView(buildProgressBar(progress, "#00B4FF"))
        addView(tv("$xpIn / $xpNext XP  ($progress%)", 11f,
            Color.parseColor("#78909C"), Gravity.CENTER).also { it.setPadding(0, dp(4), 0, 0) })
    })

    // XP per livello prossimo
    root.addView(sectionCard("#00101A", "#0288D1") {
        addView(tv("🔭 Prossimi livelli", 15f, Color.parseColor("#4FC3F7"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        val baseLevel = p?.level ?: 1
        for (lv in baseLevel..(baseLevel + 4)) {
            val needed = (1..lv).sumOf { it * 150L }
            addView(rowText("Livello ${lv + 1}", "$needed XP totali", "#0288D1", "#B3E5FC"))
        }
    })

    // Potere
    root.addView(sectionCard("#0A0A1A", "#00BCD4") {
        addView(tv("⚔️ Potere di Battaglia", 15f, Color.parseColor("#4DD0E1"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        addView(rowText("💥 Potere totale", "${p?.power ?: 0}", "#00BCD4", "#FFFFFF"))
        addView(tv("Il potere si accumula raccogliendo uova e allenandosi in palestra.",
            11f, Color.parseColor("#9999CC"), Gravity.START).also { it.setPadding(0, dp(6), 0, 0) })
    })
}

// ── TAB 2: MVC ────────────────────────────────────────────────
internal fun PlayerProfileActivity.buildMvcTab(root: LinearLayout) {
    val c = this
    val mvcBalance = SavedManager.getMvcBalance(c)
    val mvcTotal   = SavedManager.getTotalEarned(c)
    val mvcToday   = MiniGameManager.totalMvcEarnedToday(c)
    val claimable  = SavedManager.canCheckInToday(c)

    fun fmtHms(ms: Long): String {
        val s = (ms / 1000).toInt()
        val h = s / 3600; val m = (s % 3600) / 60; val sec = s % 60
        return "%02d:%02d:%02d".format(h, m, sec)
    }

    fun makeButton(label: String, color: String, onClick: () -> Unit): Button =
        Button(c).apply {
            text = label; textSize = 15f; setTextColor(Color.WHITE)
            background = GradientDrawable().apply {
                shape = GradientDrawable.RECTANGLE; cornerRadius = dp(50).toFloat()
                setColor(Color.parseColor(color))
            }
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(50))
                .also { it.topMargin = dp(8) }
            setOnClickListener { onClick() }
        }

    // ── Saldo ──
    root.addView(sectionCard("#001500", "#00FF88") {
        addView(tv("💰 Huntix Coins (MVC)", 16f, Color.parseColor("#66FFB2"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(12)) })
        addView(rowText("💳 Saldo disponibile",   SavedManager.formatMvc(mvcBalance), "#00FF88", "#FFFFFF"))
        addView(rowText("📈 Totale guadagnato",  SavedManager.formatMvc(mvcTotal),   "#00FF88", "#A5D6A7"))
        addView(rowText("📅 Guadagnati oggi",    "$mvcToday MVC",                       "#00FF88", "#A5D6A7"))
    })

    // ── Check-in giornaliero ──
    root.addView(sectionCard("#0A1A00", "#7CB342") {
        addView(tv("📅 Check-in Giornaliero", 15f, Color.parseColor("#AED581"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        if (claimable) {
            addView(tv("Riscatta il tuo bonus quotidiano di +10 MVC! 🎁", 12f,
                Color.parseColor("#0F0F2A"), Gravity.START).also { it.setPadding(0, 0, 0, dp(8)) })
            addView(makeButton("🎁  Riscatta +10 MVC", "#00FF88") {
                val got = SavedManager.doDailyCheckIn(c)
                if (got > 0) {
                    Toast.makeText(c, "+$got MVC! 🎉", Toast.LENGTH_LONG).show()
                    recreate()
                } else {
                    Toast.makeText(c, "Già riscattato oggi.", Toast.LENGTH_SHORT).show()
                }
            })
        } else {
            addView(tv("✅ Check-in già riscattato oggi!", 13f,
                Color.parseColor("#A5D6A7"), Gravity.START).also { it.setPadding(0, 0, 0, dp(4)) })
            addView(tv("⏳ Prossimo tra: ${fmtHms(SavedManager.millisUntilNextCheckIn())}", 12f,
                Color.parseColor("#0F0F2A"), Gravity.START).also { it.setPadding(0, dp(4), 0, dp(8)) })
        }
    })

    // ── Bonus installazione (passivo) ──
    root.addView(sectionCard("#001A1A", "#26A69A") {
        addView(tv("📱 Bonus Presenza App", 15f, Color.parseColor("#80CBC4"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        addView(tv("MVC aumentano dal momento dell'installazione: il solo " +
                   "fatto di avere l'app installata genera guadagni passivi.",
            12f, Color.parseColor("#0F0F2A"), Gravity.START).also { it.setPadding(0, 0, 0, dp(6)) })
        addView(rowText("⚡ Guadagno passivo",
            "${String.format("%.3f", SavedManager.getInstallRatePerHour())} MVC/ora", "#26A69A", "#B2DFDB"))
    })

    // ── Come guadagnare ──
    root.addView(sectionCard("#001000", "#388E3C") {
        addView(tv("ℹ️ Come guadagnare MVC", 15f, Color.parseColor("#A5D6A7"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        val tips = listOf(
            "📅 Check-in giornaliero (+10 MVC al giorno)",
            "📱 Bonus presenza app (MVC passivi dall'installazione)",
            "⛏️ Mining delle uova schiuse (MVC nel tempo)",
            "🥚 Raccogliere uova rare ed epic",
            "🎮 Mini giochi (Memory, Carte, Match-3, ecc.)",
            "⚔️ Vincere battaglie contro altri giocatori",
            "🤝 Invitare amici (referral +500 MVC)",
            "👑 Ricompense VIP e eventi"
        )
        tips.forEach {
            addView(tv("• $it", 12f, Color.parseColor("#0F0F2A"), Gravity.START)
                .also { v -> v.setPadding(dp(4), dp(3), 0, dp(3)) })
        }
    })

    // Uova regalo nell'inventario
    val rarities = listOf("common","uncommon","rare","epic","legendary")
    val hasGift  = rarities.any { SavedManager.getGiftEggCount(c, it) > 0 }
    if (hasGift) {
        root.addView(sectionCard("#1A0010", "#E91E63") {
            addView(tv("🥚 Uova Regalo (da schiudere)", 15f, Color.parseColor("#F48FB1"), Gravity.START, true)
                .also { it.setPadding(0, 0, 0, dp(8)) })
            rarities.forEach { rarity ->
                val count = SavedManager.getGiftEggCount(c, rarity)
                if (count > 0) {
                    val emoji = when (rarity) {
                        "common"    -> "🥚"; "uncommon" -> "🌿🥚"; "rare"      -> "💙🥚"
                        "epic"      -> "💜🥚"; "legendary" -> "🌟🥚"; else -> "🥚"
                    }
                    addView(rowText("$emoji ${rarity.replaceFirstChar { it.uppercase() }}", "×$count", "#E91E63", "#FFFFFF"))
                }
            }
        })
    }
}

// ── TAB 3: GEMME ──────────────────────────────────────────────
internal fun PlayerProfileActivity.buildGemsTab(root: LinearLayout) {
    val p    = PlayerProfileManager.myProfile
    val gems = p?.gems ?: 0

    root.addView(sectionCard("#1A0030", "#A855F7") {
        addView(tv("💎 Le Tue Gemme", 16f, Color.parseColor("#D8B4FE"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(12)) })

        // Big gem display
        addView(LinearLayout(this@buildGemsTab).apply {
            orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER
            setPadding(0, dp(12), 0, dp(12))
            addView(tv("💎", 56f, Color.WHITE, Gravity.CENTER))
            addView(tv("  $gems", 48f, Color.WHITE, Gravity.CENTER, true))
        })

        addView(tv("gemme possedute", 13f, Color.parseColor("#D8B4FE"), Gravity.CENTER)
            .also { it.setPadding(0, 0, 0, dp(12)) })
    })

    root.addView(sectionCard("#120020", "#7B1FA2") {
        addView(tv("🛒 Cosa puoi fare con le gemme", 15f, Color.parseColor("#E1BEE7"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        val uses = listOf(
            "🖼️  Sbloccare frame avatar speciali",
            "🎭  Acquistare skin per le uova",
            "🗺️  Personalizzare il tema della mappa",
            "⚡  Ricaricare energia in anticipo",
            "🃏  Partite extra ai Mini Giochi"
        )
        uses.forEach {
            addView(tv("• $it", 12f, Color.parseColor("#D1C4E9"), Gravity.START)
                .also { v -> v.setPadding(dp(4), dp(4), 0, dp(4)) })
        }
    })

    root.addView(sectionCard("#0A0020", "#6A1B9A") {
        addView(tv("💡 Come ottenere gemme", 15f, Color.parseColor("#D1C4E9"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        val sources = listOf(
            "🏆  Completare achievement speciali",
            "📅  Bonus login giornaliero",
            "🌟  Schiudere un uovo Leggendario",
            "🎉  Premi degli eventi stagionali",
            "🤝  Invitare amici che si registrano"
        )
        sources.forEach {
            addView(tv("• $it", 12f, Color.parseColor("#D8B4FE"), Gravity.START)
                .also { v -> v.setPadding(dp(4), dp(4), 0, dp(4)) })
        }
    })
}

// ── TAB 4: STATISTICHE ────────────────────────────────────────
internal fun PlayerProfileActivity.buildStatsTab(root: LinearLayout) {
    val p         = PlayerProfileManager.myProfile
    val gamesPlayed = MiniGameManager.totalGamesPlayedToday(this)
    val streak    = MiniGameManager.getCurrentStreak(this)

    // Uova
    root.addView(sectionCard("#001A10", "#00FF88") {
        addView(tv("🥚 Uova Raccolte", 15f, Color.parseColor("#66FFB2"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        addView(rowText("🥚 Totale",       "${p?.eggsFound ?: 0}",       "#00FF88", "#FFFFFF"))
        addView(rowText("⚪ Common",        "${p?.commonFound ?: 0}",     "#78909C", "#CFD8DC"))
        addView(rowText("🟢 Uncommon",      "${p?.uncommonFound ?: 0}",   "#66BB6A", "#0F0F2A"))
        addView(rowText("🔵 Rare",          "${p?.rareFound ?: 0}",       "#42A5F5", "#BBDEFB"))
        addView(rowText("🟣 Epic",          "${p?.epicFound ?: 0}",       "#AB47BC", "#E1BEE7"))
        addView(rowText("⭐ Legendary",     "${p?.legendaryFound ?: 0}",  "#FFB300", "#FFF9C4"))
        addView(rowText("📅 Sett. corrente","${p?.weeklyEggsFound ?: 0}", "#00FF88", "#A5D6A7"))
        // Memoria condivisa "DOVE ho trovato l'uovo" (universo unico Unity+Android)
        addView(rowText("🗺️ Bestiario città","${p?.cityEggDexCount ?: 0} voci scoperte", "#66FFB2", "#A5D6A7"))
        // Fase 1 · registro attività: la riga diventa l'ingresso al diario
        // consultabile, con filtri e cronologia delle uova posizionali.
        addView(rowText("📍 Dove le ho trovate","${p?.cityEggWhere ?: 0} luoghi salvati →", "#66FFB2", "#A5D6A7")
            .also { row ->
                row.isClickable = true
                row.setOnClickListener {
                    startActivity(Intent(this@buildStatsTab,
                        com.intelligame.huntix.ActivityLogActivity::class.java))
                }
            })
        // Fase 2 · voce 13: ingresso alle esche; la quantita' resta quella di
        // EggNutrimentManager, qui si sceglie solo l'aroma da usare nel lancio.
        addView(rowText("🍎 Esche per le uova","scegli un aroma →", "#FFCC80", "#FFE0B2")
            .also { row ->
                row.isClickable = true
                row.setOnClickListener {
                    startActivity(Intent(this@buildStatsTab,
                        com.intelligame.huntix.BaitActivity::class.java))
                }
            })
        // Fase 2 · voce 14: dove sono state raccolte le risorse e le uova.
        addView(rowText("🧺 Raccolte nel mondo","vedi uova e luoghi →", "#A5D6A7", "#C8E6C9")
            .also { row ->
                row.isClickable = true
                row.setOnClickListener {
                    startActivity(Intent(this@buildStatsTab,
                        com.intelligame.huntix.ResourceHarvestActivity::class.java))
                }
            })
        // Fase 2 · voce 15: unisci 3 uova schiuse sugli slot già esistenti.
        addView(rowText("🥚 Fondi le uova","crafting gratuito →", "#FFD54F", "#FFF3E0")
            .also { row ->
                row.isClickable = true
                row.setOnClickListener {
                    startActivity(Intent(this@buildStatsTab,
                        com.intelligame.huntix.CraftActivity::class.java))
                }
            })
        // Fase 2 · voce 11: collezione uova, ordinamenti e squadra separata.
        addView(rowText("🥚 Le tue uova","ordina e squadra →", "#B39DDB", "#EDE7F6")
            .also { row ->
                row.isClickable = true
                row.setOnClickListener {
                    startActivity(Intent(this@buildStatsTab,
                        com.intelligame.huntix.EggCollectionActivity::class.java))
                }
            })
        val homeTxt = p?.cityHome?.split("|")?.firstOrNull()?.takeIf { it.isNotBlank() }
        if (homeTxt != null) {
            addView(rowText("🏠 Casa città", homeTxt, "#66FFB2", "#A5D6A7"))
        }
    })

    // Mandato §13: MiCittà nel mondo, con accesso diretto alle due aree.
    root.addView(sectionCard("#1A0A24", "#E040FB") {
        addView(tv("🌍 Aree globali e MiCittà", 15f, Color.parseColor("#F0ABFC"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        addView(tv(GlobalAreas.summary(this@buildStatsTab), 11f, Color.WHITE, Gravity.START)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        addView(Button(this@buildStatsTab).apply {
            text = "📦 Area Inventario"
            setOnClickListener {
                startActivity(Intent(this@buildStatsTab,
                    com.intelligame.huntix.EggCollectionActivity::class.java))
            }
        })
        addView(Button(this@buildStatsTab).apply {
            text = "⚡ Area Abilità"
            setOnClickListener {
                startActivity(Intent(this@buildStatsTab,
                    com.intelligame.huntix.ui.AbilityActivity::class.java))
            }
        })
    })

    // Mini giochi
    root.addView(sectionCard("#001530", "#00B4FF") {
        addView(tv("🎮 Mini Giochi", 15f, Color.parseColor("#66CCFF"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        addView(rowText("🎮 Partite oggi",    "$gamesPlayed",         "#00B4FF", "#FFFFFF"))
        addView(rowText("🔥 Streak attivo",   "$streak giorni",       "#FF6B35", "#FFCCBC"))
        addView(rowText("💰 MVC oggi",        "${MiniGameManager.totalMvcEarnedToday(this@buildStatsTab)} MVC", "#00FF88", "#A5D6A7"))
    })

    // Palestra
    root.addView(sectionCard("#1A1000", "#FF9800") {
        addView(tv("🏋️ Palestra & Forza", 15f, Color.parseColor("#FFB74D"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        addView(rowText("🏋️ Allenamenti totali", "${p?.gymTrainings ?: 0}",  "#FF9800", "#FFFFFF"))
        addView(rowText("🏟️ Palestre visitate",   "${p?.gymsVisited ?: 0}",   "#FF9800", "#FFCC80"))
        addView(rowText("💪 Forza attuale",        "${p?.strength ?: 0}",      "#FF9800", "#FFCC80"))
        addView(rowText("⚡ Energia attuale",      "${p?.energy ?: 100}/100",  "#FFC107", "#FFECB3"))
    })

    // Generale
    root.addView(sectionCard("#100010", "#A855F7") {
        addView(tv("📊 Generale", 15f, Color.parseColor("#D8B4FE"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        addView(rowText("📅 Giorni di login",  "${p?.totalLoginDays ?: 0}", "#A855F7", "#FFFFFF"))
        addView(rowText("⭐ XP settimana",     "${p?.weeklyXp ?: 0L} XP",  "#A855F7", "#E1BEE7"))
    })
}

// ── TAB 5: BADGE ──────────────────────────────────────────────
internal fun PlayerProfileActivity.buildBadgesTab(root: LinearLayout) {
    val locationBadges = LocationBadge.loadAll(this)

    // Location badges
    root.addView(sectionCard("#0A0A1A", "#00B4FF") {
        addView(tv("📍 Badge Luogo (${locationBadges.size})", 15f, Color.parseColor("#66CCFF"),
            Gravity.START, true).also { it.setPadding(0, 0, 0, dp(8)) })
        if (locationBadges.isEmpty()) {
            addView(tv("Nessun badge ancora — visita luoghi speciali nella mappa! 🗺️",
                12f, Color.parseColor("#9999CC"), Gravity.START))
        } else {
            val wrap = PlayerProfileActivity.FlowLayout(this@buildBadgesTab)
            locationBadges.forEach { badge ->
                wrap.addView(tv("${badge.emoji} ${badge.name}", 12f, Color.WHITE, Gravity.CENTER).apply {
                    background = GradientDrawable().apply {
                        shape = GradientDrawable.RECTANGLE; cornerRadius = dp(20).toFloat()
                        setColor(Color.parseColor("#0D2A4A"))
                    }
                    setPadding(dp(10), dp(6), dp(10), dp(6))
                    (layoutParams as? ViewGroup.MarginLayoutParams)?.apply {
                        marginEnd = dp(6); bottomMargin = dp(6)
                    }
                })
            }
            addView(wrap)
        }
    })

    // Bottone mini giochi
    root.addView(Button(this).apply {
        text = "🎮 Vai ai Mini Giochi"
        textSize = 15f; setTextColor(Color.WHITE)
        background = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE; cornerRadius = dp(50).toFloat()
            setColor(Color.parseColor("#E91E63"))
        }
        layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(52))
            .also { it.topMargin = dp(16) }
        setOnClickListener {
            startActivity(Intent(this@buildBadgesTab,
                com.intelligame.huntix.MiniGamesHubActivity::class.java))
        }
    })
}

private fun PlayerProfileActivity.genderLabel(gender: String?): String = when (gender) {
    "male" -> "♂️  Maschio"
    "female" -> "♀️  Femmina"
    else -> "⚧  Non definito"
}

// ── Card crescita (mirror Unity via GrowthStateSync) ─────────────
private fun PlayerProfileActivity.buildGrowthCard(): LinearLayout {
    val p = PlayerProfileManager.myProfile
    val level = p?.level ?: 1
    // Mirror reale ricevuto da Unity (la sync crescita aumenta growthLevel);
    // senza mirror i valori 4D restano i default e mostriamo "—".
    val hasMirror = (p?.growthLevel ?: 0) > 0

    val age = when {
        !hasMirror -> "Gioca in MiCittà per sbloccarla!"
        p!!.growthAge < 0.40 -> "🍼 Bambino"
        p.growthAge < 0.48 -> "🚸 Ragazzino"
        p.growthAge < 0.56 -> "🧑 Adolescente"
        p.growthAge < 0.62 -> "👨 Giovane adulto"
        else -> "🧔 Adulto"
    }

    val heightPct = if (hasMirror) (p!!.growthHeight * 100).toInt() else 0
    val propPct   = if (hasMirror) (p!!.growthProportion * 100).toInt() else 0
    val shapePct  = if (hasMirror) (p!!.growthShape * 100).toInt() else 0

    // Trofei Egg of Growth: si basano sul livello XP (fonte di verità),
    // identico alla logica che schiude le uova (livelli chiave).
    val keyLevels = intArrayOf(5, 10, 20, 35, 50)
    val reached   = keyLevels.filter { it <= level }
    val nextKey   = keyLevels.firstOrNull { it > level }

    return sectionCard("#002018", "#00E5A0") {
        addView(tv("🌱 Crescita del personaggio", 15f, Color.parseColor("#66FFB2"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        addView(rowText("🧬 Fase di crescita", age, "#66BB6A", "#FFFFFF"))
        addView(spacer(dp(4)))
        if (hasMirror) {
            addView(tv("📏 Statura  " + ((p!!.growthHeight * 100).toInt()) + "%", 12f,
                Color.parseColor("#66BB6A"), Gravity.START))
            addView(buildProgressBar(heightPct, "#00E5A0"))
            addView(tv("⚖️ Complessione  " + propPct + "%", 12f,
                Color.parseColor("#66BB6A"), Gravity.START).also { it.setPadding(0, dp(6), 0, 0) })
            addView(buildProgressBar(propPct, "#26C6DA"))
            addView(tv("🏋️️ Corporatura  " + shapePct + "%", 12f,
                Color.parseColor("#66BB6A"), Gravity.START).also { it.setPadding(0, dp(6), 0, 0) })
            addView(buildProgressBar(shapePct, "#FFB74D"))
        }
        addView(spacer(dp(8)))

        // Trofei Egg of Growth
        addView(tv("🥚 Trofei Egg of Growth", 13f, Color.parseColor("#66FFB2"), Gravity.START, true)
            .also { it.setPadding(0, 0, 0, dp(4)) })
        if (reached.isEmpty()) {
            addView(tv("Nessuno ancora — ogni uovo cresce con te ai livelli 5, 10, 20, 35 e 50.", 11f,
                Color.parseColor("#8A8AD0"), Gravity.START))
        } else {
            val wrap = PlayerProfileActivity.FlowLayout(this@buildGrowthCard)
            reached.forEach { lv ->
                val rarity = when {
                    lv >= 50 -> "⭐"; lv >= 35 -> "🟣"; lv >= 20 -> "🔵"; lv >= 10 -> "🟢"; else -> "⚪"
                }
                wrap.addView(tv("$rarity Livello $lv", 12f, Color.WHITE, Gravity.CENTER).apply {
                    background = GradientDrawable().apply {
                        shape = GradientDrawable.RECTANGLE; cornerRadius = dp(20).toFloat()
                        setColor(Color.parseColor("#0A3D2A"))
                    }
                    setPadding(dp(10), dp(6), dp(10), dp(6))
                    (layoutParams as? ViewGroup.MarginLayoutParams)?.apply {
                        marginEnd = dp(6); bottomMargin = dp(6)
                    }
                })
            }
            addView(wrap)
            if (nextKey != null) {
                addView(tv("➡️ Prossimo trofeo al livello $nextKey", 11f,
                    Color.parseColor("#8A8AD0"), Gravity.START).also { it.setPadding(0, dp(4), 0, 0) })
            }
        }
        addView(spacer(dp(2)))
        addView(tv("La crescita si sblocca giocando in MiCittà: il personaggio matura col tuo livello XP e le uova si schiudono ai livelli chiave.", 10f,
            Color.parseColor("#6F9E8C"), Gravity.START))
    }
}

private fun PlayerProfileActivity.showGpsEditDialog() {
    val p = PlayerProfileManager.myProfile ?: return
    val ctx = this
    val currentLat = if (Math.abs(p.gpsLat) > 0.001) String.format("%.5f", p.gpsLat) else ""
    val currentLng = if (Math.abs(p.gpsLng) > 0.001) String.format("%.5f", p.gpsLng) else ""

    val latInput = EditText(ctx).apply {
        setText(currentLat); setHint("Latitudine (es. 41.9028)"); setHintTextColor(Color.parseColor("#555577"))
        inputType = android.text.InputType.TYPE_CLASS_NUMBER or android.text.InputType.TYPE_NUMBER_FLAG_DECIMAL or android.text.InputType.TYPE_NUMBER_FLAG_SIGNED
        setTextColor(Color.WHITE); textSize = 15f
    }
    val lngInput = EditText(ctx).apply {
        setText(currentLng); setHint("Longitudine (es. 12.4964)"); setHintTextColor(Color.parseColor("#555577"))
        inputType = android.text.InputType.TYPE_CLASS_NUMBER or android.text.InputType.TYPE_NUMBER_FLAG_DECIMAL or android.text.InputType.TYPE_NUMBER_FLAG_SIGNED
        setTextColor(Color.WHITE); textSize = 15f
    }
    val container = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL; setPadding(dp(24), dp(16), dp(24), 0)
        addView(tv("Inserisci le nuove coordinate GPS:", 14f, Color.WHITE, Gravity.START)
            .also { it.setPadding(0, 0, 0, dp(8)) })
        addView(latInput)
        addView(lngInput)
    }
    android.app.AlertDialog.Builder(ctx)
        .setTitle("Modifica Posizione GPS")
        .setView(container)
        .setPositiveButton("Salva") { _, _ ->
            val lat = latInput.text.toString().toDoubleOrNull()
            val lng = lngInput.text.toString().toDoubleOrNull()
            if (lat != null && lng != null && Math.abs(lat) > 0.001 && Math.abs(lng) > 0.001) {
                p.gpsLat = lat; p.gpsLng = lng
                PlayerProfileManager.persistMyProfile()
                Toast.makeText(ctx, "GPS aggiornato: $lat, $lng", Toast.LENGTH_SHORT).show()
                recreate()
            } else {
                Toast.makeText(ctx, "Coordinate non valide!", Toast.LENGTH_SHORT).show()
            }
        }
        .setNegativeButton("Annulla", null)
        .show()
}
