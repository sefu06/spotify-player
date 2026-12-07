
const express = require("express");
const crypto = require("crypto");

const app = express();
const PORT = 8888;

const CLIENT_ID = "95bfb63f35484c319a147bf47ef1de4f";
const REDIRECT_URI = "http://127.0.0.1:8888/callback";

const SCOPES = [
    "user-read-playback-state",
    "user-read-currently-playing",
    "user-modify-playback-state",
    "user-top-read"
].join(" ");

let codeVerifier = null;
let savedState = null;
let tokens = null;

// Generate PKCE values
function generateCodeVerifier() {
    return crypto.randomBytes(32).toString("base64url");
}

function generateCodeChallenge(verifier) {
    return crypto
        .createHash("sha256")
        .update(verifier)
        .digest("base64url");
}

// Start Spotify login
app.get("/login", (req, res) => {
    codeVerifier = generateCodeVerifier();
    savedState = crypto.randomBytes(16).toString("hex");

    const challenge = generateCodeChallenge(codeVerifier);

    const authURL = new URL(
        "https://accounts.spotify.com/authorize"
    );

    authURL.search = new URLSearchParams({
        client_id: CLIENT_ID,
        response_type: "code",
        redirect_uri: REDIRECT_URI,
        code_challenge_method: "S256",
        code_challenge: challenge,
        scope: SCOPES,
        state: savedState
    }).toString();

    res.redirect(authURL.toString());
});

// Spotify redirects here after login
app.get("/callback", async (req, res) => {
    try {
        const { code, state, error } = req.query;

        if (error) {
            return res.status(400).send("Spotify authorization denied: " + error);
        }

        if (!code || !state || state !== savedState || !codeVerifier) {
            return res.status(400).send("Invalid authorization callback.");
        }

        const response = await fetch(
            "https://accounts.spotify.com/api/token",
            {
                method: "POST",
                headers: {
                    "Content-Type": "application/x-www-form-urlencoded"
                },
                body: new URLSearchParams({
                    client_id: CLIENT_ID,
                    grant_type: "authorization_code",
                    code,
                    redirect_uri: REDIRECT_URI,
                    code_verifier: codeVerifier
                })
            }
        );

        const data = await response.json();

        if (!response.ok) {
            console.error(data);
            return res.status(response.status).send("Token exchange failed.");
        }

        tokens = {
            accessToken: data.access_token,
            refreshToken: data.refresh_token,
            expiresAt: Date.now() + data.expires_in * 1000
        };

        codeVerifier = null;
        savedState = null;

        res.send(`
      <h1>Spotify connected!</h1>
      <p>Your ESP32 Spotify server is authorized.</p>
      <p>You can close this tab.</p>
    `);

        console.log("Spotify account connected!");
    } catch (error) {
        console.error(error);
        res.status(500).send("Authentication error.");
    }
});

// Refresh access token when necessary
async function refreshAccessToken() {
    if (!tokens?.refreshToken) {
        throw new Error("Please connect Spotify first: visit /login");
    }

    const response = await fetch(
        "https://accounts.spotify.com/api/token",
        {
            method: "POST",
            headers: {
                "Content-Type": "application/x-www-form-urlencoded"
            },
            body: new URLSearchParams({
                client_id: CLIENT_ID,
                grant_type: "refresh_token",
                refresh_token: tokens.refreshToken
            })
        }
    );

    const data = await response.json();

    if (!response.ok) {
        throw new Error("Token refresh failed: " + JSON.stringify(data));
    }

    tokens.accessToken = data.access_token;
    tokens.expiresAt = Date.now() + data.expires_in * 1000;

    if (data.refresh_token) {
        tokens.refreshToken = data.refresh_token;
    }
}

// Make authenticated Spotify API requests
async function spotifyRequest(endpoint, options = {}) {
    if (!tokens) {
        throw new Error("Spotify is not connected. Visit /login first.");
    }

    if (Date.now() >= tokens.expiresAt - 60000) {
        await refreshAccessToken();
    }

    let response = await fetch(
        "https://api.spotify.com/v1" + endpoint,
        {
            ...options,
            headers: {
                Authorization: `Bearer ${tokens.accessToken}`,
                ...options.headers
            }
        }
    );

    if (response.status === 401) {
        await refreshAccessToken();

        response = await fetch(
            "https://api.spotify.com/v1" + endpoint,
            {
                ...options,
                headers: {
                    Authorization: `Bearer ${tokens.accessToken}`,
                    ...options.headers
                }
            }
        );
    }

    return response;
}

// Get current playback information
app.get("/api/now-playing", async (req, res) => {
    try {
        const response = await spotifyRequest("/me/player");

        if (response.status === 204) {
            return res.json({ playing: false, message: "Nothing is playing." });
        }

        const data = await response.json();

        if (!response.ok) {
            return res.status(response.status).json(data);
        }

        res.json({
            playing: data.is_playing,
            progress_ms: data.progress_ms,
            duration_ms: data.item?.duration_ms,
            song: data.item?.name,
            artist: data.item?.artists?.map(a => a.name).join(", "),
            album: data.item?.album?.name,
            artwork: data.item?.album?.images?.[0]?.url
        });
    } catch (error) {
        res.status(500).json({ error: error.message });
    }
});



app.get("/api/top-tracks", async (req, res) => {
    try {
        // Spotify supports three time ranges
        const validRanges = [
            "short_term",
            "medium_term",
            "long_term"
        ];

        const range = validRanges.includes(req.query.range)
            ? req.query.range
            : "short_term";

        // Request the user's top 5 tracks
        const response = await spotifyRequest(
            `/me/top/tracks?limit=5&time_range=${range}`
        );

        const data = await response.json();

        if (!response.ok) {
            return res.status(response.status).json(data);
        }

        // Return only the information our ESP32 needs
        const tracks = data.items.map(track => ({
            name: track.name,
            artists: track.artists.map(a => a.name).join(", "),
            album: track.album.name,
            artwork: track.album.images?.[0]?.url || ""
        }));

        res.json({ tracks });

    } catch (error) {
        console.error("Top tracks error:", error);

        res.status(500).json({
            error: error.message
        });
    }
});


// Playback controls
app.post("/api/pause", async (req, res) => {
    const response = await spotifyRequest("/me/player/pause", {
        method: "PUT"
    });
    res.sendStatus(response.status);
});

app.post("/api/play", async (req, res) => {
    const response = await spotifyRequest("/me/player/play", {
        method: "PUT"
    });
    res.sendStatus(response.status);
});

app.post("/api/next", async (req, res) => {
    const response = await spotifyRequest("/me/player/next", {
        method: "POST"
    });
    res.sendStatus(response.status);
});

app.post("/api/previous", async (req, res) => {
    const response = await spotifyRequest("/me/player/previous", {
        method: "POST"
    });
    res.sendStatus(response.status);
});

app.listen(PORT, "0.0.0.0", () => {
    console.log(`Spotify server running at http://0.0.0.0:${PORT}`);
    console.log(`Open http://127.0.0.1:${PORT}/login to connect Spotify`);
});
