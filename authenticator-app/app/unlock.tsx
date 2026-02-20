/**
 * SchichtID Authenticator — Vault Unlock Screen
 * Handles biometric unlock + PIN fallback.
 */

import React, { useEffect, useState, useRef } from 'react';
import {
  View, Text, StyleSheet, TextInput, TouchableOpacity,
  KeyboardAvoidingView, Platform, Vibration, Alert,
} from 'react-native';
import * as LocalAuthentication from 'expo-local-authentication';
import * as Haptics from 'expo-haptics';
import { Svg, Circle, Path } from 'react-native-svg';
import {
  AppConfig, retrieveKeyWithBiometrics, deriveVaultKey, setVaultKey,
  loadAccounts, wipeVault,
} from '../lib/storage';

interface Props {
  config: AppConfig;
  onUnlocked: () => void;
}

export default function UnlockScreen({ config, onUnlocked }: Props) {
  const [pin, setPin]         = useState('');
  const [error, setError]     = useState('');
  const [attempts, setAttempts] = useState(0);
  const [shaking, setShaking] = useState(false);
  const inputRef = useRef<TextInput>(null);

  // ── Auto-trigger biometric on mount ───────────────────────────────────────
  useEffect(() => {
    if (config.biometricEnabled) triggerBiometric();
    else setTimeout(() => inputRef.current?.focus(), 300);
  }, []);

  async function triggerBiometric() {
    const hardware = await LocalAuthentication.hasHardwareAsync();
    const enrolled = await LocalAuthentication.isEnrolledAsync();
    if (!hardware || !enrolled) return;

    const result = await LocalAuthentication.authenticateAsync({
      promptMessage: 'Unlock SchichtID',
      fallbackLabel: 'Enter PIN',
      cancelLabel: 'Cancel',
      disableDeviceFallback: false,
    });

    if (result.success) {
      const key = await retrieveKeyWithBiometrics();
      if (key) {
        setVaultKey(key);
        await Haptics.notificationAsync(Haptics.NotificationFeedbackType.Success);
        onUnlocked();
      } else {
        setError('Vault key not found. Please re-enable biometrics in settings.');
      }
    }
  }

  async function submitPin() {
    if (pin.length < 4) return;
    const key = await deriveVaultKey(pin);
    setVaultKey(key);

    // Verify the key is correct by trying to decrypt accounts
    try {
      await loadAccounts();
      await Haptics.notificationAsync(Haptics.NotificationFeedbackType.Success);
      onUnlocked();
    } catch {
      setVaultKey(''); // clear wrong key
      const newAttempts = attempts + 1;
      setAttempts(newAttempts);
      setPin('');
      setError(`Incorrect PIN (${newAttempts}/5)`);
      Vibration.vibrate([0, 80, 50, 80]);

      if (newAttempts >= 5) {
        Alert.alert(
          'Too Many Attempts',
          'Your vault has been locked. Reset it to start over (all data will be lost).',
          [
            { text: 'Cancel', style: 'cancel' },
            { text: 'Reset Vault', style: 'destructive', onPress: () => wipeVault() },
          ]
        );
      }
    }
  }

  // ── PIN dot indicators ────────────────────────────────────────────────────
  const maxDots = 6;
  const dots = Array.from({ length: maxDots }, (_, i) => i < pin.length);

  return (
    <KeyboardAvoidingView
      style={styles.container}
      behavior={Platform.OS === 'ios' ? 'padding' : 'height'}
    >
      {/* Logo */}
      <View style={styles.logoWrap}>
        <Svg width={64} height={64} viewBox="0 0 32 32">
          <Circle cx={16} cy={16} r={16} fill="#6366f1" />
          <Circle cx={16} cy={11} r={5} fill="white" />
          <Path d="M6 28c0-5.5 4.5-10 10-10s10 4.5 10 10" fill="white" opacity={0.9} />
        </Svg>
        <Text style={styles.appName}>SchichtID</Text>
        <Text style={styles.subtitle}>Authenticator</Text>
      </View>

      {/* PIN dots */}
      {config.pinEnabled && (
        <View style={styles.pinSection}>
          <Text style={styles.pinLabel}>Enter PIN</Text>
          <View style={styles.dotsRow}>
            {dots.map((filled, i) => (
              <View key={i} style={[styles.dot, filled && styles.dotFilled]} />
            ))}
          </View>
          {error ? <Text style={styles.errorText}>{error}</Text> : null}

          {/* Hidden input captures keyboard */}
          <TextInput
            ref={inputRef}
            value={pin}
            onChangeText={v => { setPin(v.replace(/\D/g, '').slice(0, maxDots)); setError(''); }}
            onSubmitEditing={submitPin}
            keyboardType="numeric"
            secureTextEntry
            maxLength={maxDots}
            style={styles.hiddenInput}
            autoFocus
          />

          <TouchableOpacity style={styles.pinSubmitBtn} onPress={submitPin} activeOpacity={0.8}>
            <Text style={styles.pinSubmitText}>Unlock</Text>
          </TouchableOpacity>
        </View>
      )}

      {/* Biometric button */}
      {config.biometricEnabled && (
        <TouchableOpacity style={styles.biometricBtn} onPress={triggerBiometric} activeOpacity={0.8}>
          <Text style={styles.biometricIcon}>🔒</Text>
          <Text style={styles.biometricText}>Use Biometrics</Text>
        </TouchableOpacity>
      )}

      {/* Fallback message */}
      {!config.pinEnabled && !config.biometricEnabled && (
        <Text style={styles.noAuthText}>Vault unlocks automatically (no PIN configured)</Text>
      )}
    </KeyboardAvoidingView>
  );
}

const styles = StyleSheet.create({
  container:      { flex:1, backgroundColor:'#0f0f1a', alignItems:'center', justifyContent:'center', paddingHorizontal:32 },
  logoWrap:       { alignItems:'center', marginBottom:48 },
  appName:        { color:'#e2e8f0', fontSize:28, fontWeight:'700', marginTop:14, letterSpacing:0.5 },
  subtitle:       { color:'#94a3b8', fontSize:14, marginTop:4 },
  pinSection:     { alignItems:'center', width:'100%' },
  pinLabel:       { color:'#94a3b8', fontSize:14, fontWeight:'600', marginBottom:20, letterSpacing:0.05 },
  dotsRow:        { flexDirection:'row', gap:14, marginBottom:24 },
  dot:            { width:14, height:14, borderRadius:7, borderWidth:2, borderColor:'#4b5563', backgroundColor:'transparent' },
  dotFilled:      { backgroundColor:'#6366f1', borderColor:'#6366f1' },
  hiddenInput:    { position:'absolute', opacity:0, width:1, height:1 },
  pinSubmitBtn:   { backgroundColor:'#6366f1', paddingVertical:14, paddingHorizontal:48, borderRadius:12, marginTop:8 },
  pinSubmitText:  { color:'white', fontWeight:'700', fontSize:15 },
  errorText:      { color:'#ef4444', fontSize:13, marginBottom:12 },
  biometricBtn:   { flexDirection:'row', alignItems:'center', gap:10, marginTop:28, padding:14, borderRadius:12, borderWidth:1, borderColor:'#374151' },
  biometricIcon:  { fontSize:22 },
  biometricText:  { color:'#e2e8f0', fontSize:14, fontWeight:'600' },
  noAuthText:     { color:'#94a3b8', fontSize:13, textAlign:'center' },
});
