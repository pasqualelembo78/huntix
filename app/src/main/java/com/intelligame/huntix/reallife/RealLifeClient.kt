package com.intelligame.huntix.reallife

import android.content.Context
import android.util.Log
import com.google.gson.Gson
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import java.util.concurrent.TimeUnit

/**
 * RealLifeClient — client HTTP per il backend Real Life (FastAPI, porta 5100).
 *
 * Endpoints usati (vedi backend/app_routes):
 *   POST /auth/local-login  -> crea/recupera utente, ritorna token
 *   POST /auth/reauth       -> rinnova token da persistent_token
 *   GET  /characters        -> lista NPC (jwt_optional, funziona anche senza auth)
 *   POST /chat              -> invia messaggio (jwt_required)
 */
object RealLifeClient {
    private const val TAG = "RealLifeClient"
    private val JSON = "application/json; charset=utf-8".toMediaType()
    private val gson = Gson()

    private val client: OkHttpClient = OkHttpClient.Builder()
        .connectTimeout(20, TimeUnit.SECONDS)
        .readTimeout(60, TimeUnit.SECONDS)
        .writeTimeout(20, TimeUnit.SECONDS)
        .build()

    // ── Auth ─────────────────────────────────────────────────────

    /** Garantisce un access token valido (login o reauth). */
    private suspend fun ensureTokens(context: Context): Boolean = withContext(Dispatchers.IO) {
        if (RealLifeAuth.getAccessToken(context).isNotBlank()) return@withContext true
        if (RealLifeAuth.getPersistentToken(context).isNotBlank()) {
            if (reauth(context)) return@withContext true
        }
        return@withContext localLogin(context)
    }

    /** Esegue una richiesta autenticata, rinnova il token e riprova una sola volta su 401. */
    private suspend fun authenticatedBody(context: Context, request: Request): Result<String> =
        withContext(Dispatchers.IO) {
            if (!ensureTokens(context)) {
                return@withContext Result.failure(Exception("Autenticazione Life non riuscita"))
            }
            try {
                fun execute(token: String): Pair<Int, String?> {
                    val authenticated = request.newBuilder()
                        .header("Authorization", "Bearer $token")
                        .build()
                    client.newCall(authenticated).execute().use { response ->
                        return response.code to response.body?.string()
                    }
                }

                var (code, raw) = execute(RealLifeAuth.getAccessToken(context))
                if (code == 401) {
                    val renewed = reauth(context) || localLogin(context)
                    if (!renewed) {
                        return@withContext Result.failure(
                            Exception("Sessione Life scaduta: autenticazione non riuscita")
                        )
                    }
                    val retry = execute(RealLifeAuth.getAccessToken(context))
                    code = retry.first
                    raw = retry.second
                }
                if (code !in 200..299) {
                    return@withContext Result.failure(
                        Exception(parseError(raw) ?: "HTTP $code")
                    )
                }
                Result.success(raw.orEmpty())
            } catch (e: Exception) {
                Result.failure(e)
            }
        }

    private suspend fun <T> authenticatedJson(
        context: Context,
        request: Request,
        parse: (String) -> T
    ): Result<T> = authenticatedBody(context, request).mapCatching(parse)

    /** Rinnova i token usando il persistent_token. Ritorna true se ok. */
    private suspend fun reauth(context: Context): Boolean = withContext(Dispatchers.IO) {
        val ptk = RealLifeAuth.getPersistentToken(context)
        if (ptk.isBlank()) return@withContext false
        val body = gson.toJson(mapOf("persistent_token" to ptk))
        val req = Request.Builder()
            .url("${RealLifeConfig.BASE_URL}/auth/reauth")
            .post(body.toRequestBody(JSON))
            .build()
        runCatching {
            client.newCall(req).execute().use { resp ->
                if (!resp.isSuccessful) return@withContext false
                val ar = gson.fromJson(resp.body!!.string(), AuthResponse::class.java)
                if (ar.accessToken.isBlank()) return@withContext false
                RealLifeAuth.saveTokens(context, ar.accessToken, ar.refreshToken, ar.persistentToken)
                true
            }
        }.onFailure { Log.w(TAG, "reauth non riuscito", it) }.getOrDefault(false)
    }

    /** Login/anonimo: crea l'utente al primo avvio tramite local-login. */
    private suspend fun localLogin(context: Context): Boolean = withContext(Dispatchers.IO) {
        val body = gson.toJson(
            mapOf(
                "username" to RealLifeAuth.getUsername(context),
                "password" to RealLifeAuth.getPassword(context),
                "birth_date" to RealLifeConfig.DEFAULT_BIRTH_DATE
            )
        )
        val req = Request.Builder()
            .url("${RealLifeConfig.BASE_URL}/auth/local-login")
            .post(body.toRequestBody(JSON))
            .build()
        runCatching {
            client.newCall(req).execute().use { resp ->
                if (!resp.isSuccessful) {
                    Log.e(TAG, "local-login fallito: HTTP ${resp.code}")
                    return@withContext false
                }
                val ar = gson.fromJson(resp.body!!.string(), AuthResponse::class.java)
                if (ar.accessToken.isBlank()) return@withContext false
                RealLifeAuth.saveTokens(context, ar.accessToken, ar.refreshToken, ar.persistentToken)
                true
            }
        }.getOrDefault(false)
    }

    // ── Characters ───────────────────────────────────────────────

    /** Recupera la lista personaggi (funziona anche senza auth). */
    suspend fun getCharacters(category: String? = null): Result<List<CharacterItem>> =
        withContext(Dispatchers.IO) {
            val url = buildString {
                append("${RealLifeConfig.BASE_URL}/characters?limit=200")
                if (!category.isNullOrBlank()) append("&category=").append(category)
            }
            val req = Request.Builder().url(url).get().build()
            runCatching {
                client.newCall(req).execute().use { resp ->
                    if (!resp.isSuccessful) {
                        return@withContext Result.failure(Exception("HTTP ${resp.code}"))
                    }
                    val arr = gson.fromJson(resp.body!!.string(), Array<CharacterItem>::class.java)
                    Result.success(arr?.toList() ?: emptyList())
                }
            }.getOrElse { Result.failure(it) }
        }

    // ── Venue character ────────────────────────────────────────

    /** Recupera il personaggio assegnato a un locale. */
    suspend fun getVenueCharacter(
        venueId: String,
        venueName: String = "",
        buildingType: String = "RESTAURANT",
        lat: Double = 0.0,
        lng: Double = 0.0
    ): Result<VenueCharacterResponse> = withContext(Dispatchers.IO) {
        val url = buildString {
            append("${RealLifeConfig.BASE_URL}/reallife/venue-character")
            append("?venue_id=").append(java.net.URLEncoder.encode(venueId, "UTF-8"))
            if (venueName.isNotBlank()) append("&venue_name=").append(java.net.URLEncoder.encode(venueName, "UTF-8"))
            append("&building_type=").append(java.net.URLEncoder.encode(buildingType, "UTF-8"))
            append("&lat=$lat&lng=$lng")
        }
        val req = Request.Builder().url(url).get().build()
        runCatching {
            client.newCall(req).execute().use { resp ->
                if (!resp.isSuccessful) return@withContext Result.failure(Exception("HTTP ${resp.code}"))
                Result.success(gson.fromJson(resp.body!!.string(), VenueCharacterResponse::class.java))
            }
        }.getOrElse { Result.failure(it) }
    }

    // ── Venue orders ─────────────────────────────────────────

    /** Crea un ordine per un locale. */
    suspend fun createOrder(
        context: Context,
        venueId: String,
        venueName: String = "",
        buildingType: String = "RESTAURANT",
        lat: Double = 0.0,
        lng: Double = 0.0,
        items: List<String>,
        userId: String? = null
    ): Result<OrderResponse> = withContext(Dispatchers.IO) {
        val body = OrderRequest(venueId, venueName, buildingType, lat, lng, items, userId)
        val req = Request.Builder()
            .url("${RealLifeConfig.BASE_URL}/reallife/order")
            .post(gson.toJson(body).toRequestBody(JSON))
            .build()
        authenticatedJson(context, req) { gson.fromJson(it, OrderResponse::class.java) }
    }

    /** Ottiene gli ordini pendenti. */
    suspend fun getOrders(context: Context, venueId: String? = null): Result<List<OrderItem>> = withContext(Dispatchers.IO) {
        val url = buildString {
            append("${RealLifeConfig.BASE_URL}/reallife/orders")
            if (!venueId.isNullOrBlank()) append("?venue_id=").append(java.net.URLEncoder.encode(venueId, "UTF-8"))
        }
        val req = Request.Builder().url(url).get().build()
        authenticatedJson(context, req) {
            gson.fromJson(it, Array<OrderItem>::class.java)?.toList() ?: emptyList()
        }
    }

    /** Completa un ordine e applica i gain. */
    suspend fun completeOrder(
        context: Context,
        orderId: Int,
        characterId: String = "",
        userId: String? = null
    ): Result<OrderCompleteResponse> = withContext(Dispatchers.IO) {
        val body = gson.toJson(mapOf("order_id" to orderId, "character_id" to characterId, "user_id" to userId))
        val req = Request.Builder()
            .url("${RealLifeConfig.BASE_URL}/reallife/order/complete")
            .post(body.toRequestBody(JSON))
            .build()
        authenticatedJson(context, req) { gson.fromJson(it, OrderCompleteResponse::class.java) }
    }

    /** Restituisce il saldo MVC. */
    suspend fun getBalance(context: Context): Result<BalanceResponse> = withContext(Dispatchers.IO) {
        val req = Request.Builder().url("${RealLifeConfig.BASE_URL}/reallife/balance").get().build()
        authenticatedJson(context, req) { gson.fromJson(it, BalanceResponse::class.java) }
    }

    /** Guadagna MVC lavorando. */
    suspend fun work(
        context: Context,
        userId: String? = null,
        buildingType: String = "RESTAURANT"
    ): Result<WorkResponse> = withContext(Dispatchers.IO) {
        val body = gson.toJson(mapOf("user_id" to userId, "building_type" to buildingType))
        val req = Request.Builder()
            .url("${RealLifeConfig.BASE_URL}/reallife/work")
            .post(body.toRequestBody(JSON))
            .build()
        authenticatedJson(context, req) { gson.fromJson(it, WorkResponse::class.java) }
    }

    /** Restituisce le capacità dell'utente. */
    suspend fun getUserSkills(context: Context): Result<UserSkillsResponse> = withContext(Dispatchers.IO) {
        val req = Request.Builder().url("${RealLifeConfig.BASE_URL}/reallife/skills").get().build()
        authenticatedJson(context, req) { gson.fromJson(it, UserSkillsResponse::class.java) }
    }

    // ── Chat ─────────────────────────────────────────────────────

    /**
     * Invia un messaggio a un personaggio. Gestisce auth + un retry su 401.
     * @return ChatResponse o eccezione in caso di errore.
     */
    suspend fun sendMessage(
        context: Context,
        characterId: String,
        text: String,
        username: String,
        venueId: String? = null
    ): Result<ChatResponse> = withContext(Dispatchers.IO) {
        val payload = ChatRequest(character = characterId, text = text, username = username, venueId = venueId)
        val req = Request.Builder()
            .url("${RealLifeConfig.BASE_URL}/chat")
            .post(gson.toJson(payload).toRequestBody(JSON))
            .build()
        authenticatedJson(context, req) { raw ->
            gson.fromJson(raw, ChatResponse::class.java) ?: ChatResponse()
        }.mapCatching { response ->
            if (response.response.isBlank() && response.error != null) {
                throw IllegalStateException(response.error)
            }
            response
        }
    }

    private fun parseError(raw: String?): String? {
        if (raw.isNullOrBlank()) return null
        return runCatching {
            val m = gson.fromJson(raw, Map::class.java)
            val detail = m["detail"]
            if (detail is Map<*, *>) {
                if (detail["code"] == "order_not_ready") {
                    val seconds = (detail["remaining_seconds"] as? Number)?.toInt()
                    return@runCatching "Ordine non ancora pronto" +
                        (seconds?.let { ": attendi $it secondi" } ?: "")
                }
                (detail["message"] ?: detail["code"])?.toString()
            } else {
                (m["message"] ?: m["error"] ?: detail)?.toString()
            }
        }.getOrNull()
    }

    // ── Fase B: mondo / bisogni / skill / mappa ──────────────

    /** Stato del mondo (data/ora/stagione/meteo). */
    suspend fun getWorldState(): Result<WorldState> = withContext(Dispatchers.IO) {
        val req = Request.Builder().url("${RealLifeConfig.BASE_URL}/reallife/world").get().build()
        runCatching {
            client.newCall(req).execute().use { resp ->
                if (!resp.isSuccessful) return@withContext Result.failure(Exception("HTTP ${resp.code}"))
                Result.success(gson.fromJson(resp.body!!.string(), WorldState::class.java))
            }
        }.getOrElse { Result.failure(it) }
    }

    /** Bisogni Sims del personaggio per l'utente corrente. */
    suspend fun getNeeds(context: Context, characterId: String): Result<Needs> = withContext(Dispatchers.IO) {
        val url = "${RealLifeConfig.BASE_URL}/reallife/needs?character_id=${java.net.URLEncoder.encode(characterId, "UTF-8")}"
        val req = Request.Builder().url(url).get().build()
        authenticatedJson(context, req) { gson.fromJson(it, Needs::class.java) }
    }

    /** Skill dell'utente + catalogo. */
    suspend fun getSkills(context: Context): Result<SkillsResponse> = withContext(Dispatchers.IO) {
        val req = Request.Builder().url("${RealLifeConfig.BASE_URL}/reallife/skills").get().build()
        authenticatedJson(context, req) { gson.fromJson(it, SkillsResponse::class.java) }
    }

    /** Mappa 2D della città con le posizioni degli NPC. */
    suspend fun getMap(): Result<MapState> = withContext(Dispatchers.IO) {
        val req = Request.Builder().url("${RealLifeConfig.BASE_URL}/reallife/map").get().build()
        runCatching {
            client.newCall(req).execute().use { resp ->
                if (!resp.isSuccessful) return@withContext Result.failure(Exception("HTTP ${resp.code}"))
                Result.success(gson.fromJson(resp.body!!.string(), MapState::class.java))
            }
        }.getOrElse { Result.failure(it) }
    }

    /** Dopo una chat: ricarica bisogni + XP skill. */
    suspend fun interact(
        context: Context,
        characterId: String,
        characterTags: List<String>
    ): Result<InteractResponse> = withContext(Dispatchers.IO) {
        val body = gson.toJson(mapOf(
            "character_id" to characterId,
            "character_tags" to characterTags,
            "interaction" to "chat"
        ))
        val req = Request.Builder()
            .url("${RealLifeConfig.BASE_URL}/reallife/interact")
            .post(body.toRequestBody(JSON))
            .build()
        authenticatedJson(context, req) { gson.fromJson(it, InteractResponse::class.java) }
    }

    suspend fun applyNeedAction(
        context: Context,
        actionId: String,
        needKey: String,
        gain: Float
    ): Result<Needs> = withContext(Dispatchers.IO) {
        val body = gson.toJson(
            mapOf("action_id" to actionId, "need_key" to needKey, "gain" to gain)
        )
        val req = Request.Builder()
            .url("${RealLifeConfig.BASE_URL}/reallife/needs/action")
            .post(body.toRequestBody(JSON))
            .build()
        authenticatedJson(context, req) { gson.fromJson(it, Needs::class.java) }
    }
}
