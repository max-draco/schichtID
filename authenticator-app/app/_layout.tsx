/**
 * SchichtID Authenticator — Root Layout
 * Handles vault unlock, biometric gate, and global state.
 */

import { useEffect, useState, useCallback } from 'react';
import { View, StyleSheet, AppState, AppStateStatus } from 'react-native';
import { Stack, SplashScreen } from 'expo-router';
import { StatusBar } from 'expo-status-bar';
import { GestureHandlerRootView } from 'react-native-gesture-handler';
import { SafeAreaProvider } from 'react-native-safe-area-context';
import * as LocalAuthentication from 'expo-local-authentication';

import {
  loadConfig, AppConfig, DEFAULT_CONFIG,
  isVaultUnlocked, lockVault, retrieveKeyWithBiometrics,
  deriveVaultKey, setVaultKey,
} from '../lib/storage';
import UnlockScreen from './unlock';

SplashScreen.preventAutoHideAsync();

export default function RootLayout() {
  const [config, setConfig]       = useState<AppConfig>(DEFAULT_CONFIG);
  const [vaultReady, setVaultReady] = useState(false);
  const [unlocked, setUnlocked]   = useState(false);
  const [loading, setLoading]     = useState(true);

  // ── Initial setup ──────────────────────────────────────────────────────────
  useEffect(() => {
    (async () => {
      const cfg = await loadConfig();
      setConfig(cfg);

      // If biometric is enabled, try to unlock automatically
      if (cfg.biometricEnabled) {
        const biometricSupported = await LocalAuthentication.hasHardwareAsync();
        const enrolled = await LocalAuthentication.isEnrolledAsync();
        if (biometricSupported && enrolled) {
          const key = await retrieveKeyWithBiometrics();
          if (key) {
            setVaultKey(key);
            setUnlocked(true);
            setVaultReady(true);
            setLoading(false);
            await SplashScreen.hideAsync();
            return;
          }
        }
      }

      // If no PIN required, auto-unlock with device-only key
      if (!cfg.pinEnabled && !cfg.biometricEnabled) {
        const key = await deriveVaultKey('');
        setVaultKey(key);
        setUnlocked(true);
        setVaultReady(true);
      }

      setLoading(false);
      await SplashScreen.hideAsync();
    })();
  }, []);

  // ── Auto-lock on background ────────────────────────────────────────────────
  useEffect(() => {
    if (!config.autoLock) return;
    let lockTimer: ReturnType<typeof setTimeout> | null = null;

    const onStateChange = (state: AppStateStatus) => {
      if (state === 'background' || state === 'inactive') {
        const delay = (config.autoLockDelay ?? 5) * 60 * 1000;
        lockTimer = setTimeout(() => {
          lockVault();
          setUnlocked(false);
        }, delay);
      } else if (state === 'active') {
        if (lockTimer) clearTimeout(lockTimer);
      }
    };

    const sub = AppState.addEventListener('change', onStateChange);
    return () => { sub.remove(); if (lockTimer) clearTimeout(lockTimer); };
  }, [config.autoLock, config.autoLockDelay]);

  const handleUnlocked = useCallback(() => {
    setUnlocked(true);
    setVaultReady(true);
  }, []);

  if (loading) {
    return (
      <View style={styles.splash}>
        <StatusBar style="light" />
      </View>
    );
  }

  if (!unlocked && (config.pinEnabled || config.biometricEnabled)) {
    return (
      <GestureHandlerRootView style={{ flex: 1 }}>
        <SafeAreaProvider>
          <StatusBar style="light" />
          <UnlockScreen config={config} onUnlocked={handleUnlocked} />
        </SafeAreaProvider>
      </GestureHandlerRootView>
    );
  }

  return (
    <GestureHandlerRootView style={{ flex: 1 }}>
      <SafeAreaProvider>
        <StatusBar style="light" />
        <Stack screenOptions={{ headerShown: false }} />
      </SafeAreaProvider>
    </GestureHandlerRootView>
  );
}

const styles = StyleSheet.create({
  splash: { flex: 1, backgroundColor: '#0f0f1a', alignItems: 'center', justifyContent: 'center' },
});
