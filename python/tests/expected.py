"""The SHA-256s of T3 for each synthetic day: the decompressed stream, the report of check without
file and input_bytes, and the rows of the book. T5 checks them against the itchl3 program."""

EXPECTED = {
    "synth": {
        "stream": "9266296a667f772f05058329a37da4b6db493bfa88001fec066b62c062c7feec",
        "report": "84d4cc727512bc93c8bc09be31dc671ec336a83514eee16a1dd6f3ca8f179b3d",
        "rows": "b89bff0d842dd81c07f8f9264ad7984de28263849a1d5e5bb8fc1121e6a19c08",
    },
    "synth_crossed": {
        "stream": "78e9dd4f025a55e13566fe9fc81924e323ce6796453645ac3792e4b1f394b33f",
        "report": "555e3e977829b5b1d513e05f2c55e5c9846dac4065e23414f7a4aaeba4618b3c",
        "rows": "37f13a85a80756db75c43fca072abf9f07a8f0f2a6e97df84558b02b85d6776a",
    },
    "a1": {
        "stream": "c134f38ccc2ac24aa3c0531064871941c905a35e12d641a965b56998db3af386",
        "report": "f699283d7d5b806c3de04a5db9ca5a768f75d0678fadf3e0e752b7449d1ecd35",
        "rows": "334c17148862eb6e727c2558d85066c94a73d24d6ee4e838635627da1eb0812f",
    },
    "o": {
        "stream": "cac602fec8a65cb5bb38d6e5482457628cab990bbc1fb60377e269636d9ff2cd",
        "report": "35e6f9e888396c2d0cc0965c0d74025fe5104c2bcea35dce695dc76d574cd0b9",
        "rows": "0ffa6057bee04c488092ae6bea98945ead8846f8605077be24127014334440f9",
    },
}
