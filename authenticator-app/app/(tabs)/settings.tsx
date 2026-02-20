/**
 * SchichtID Authenticator — Settings Tab
 */

import React, { useState, useEffect, useCallback } from 'react';
import {
  View, Text, StyleSheet, ScrollView, Switch, TouchableOpacity,
  TextInput, Alert, ActivityIndicator,
} from 'react-native';
import { SafeAreaView } from 'react-native-safe-area-context';
import * as LocalAuthentication from 'expo-local-authentication';

import {
  loadConfig, saveConfig, AppConfig, DEFAULT_CONFIG,
  deriveVaultKey, storeKeyWithBiometrics, wipeVault,
} from '../../lib/storage';
import { healthCheck } from '../../lib/api';

export default function SettingsScreen() {
  const [config, setConfig]       = useState<AppConfig>(DEFAULT_CONFIG);
  const [serverUrl, setServerUrl] = useState('');
  const [testing, setTesting]     = useState(false);
  const [testResult, setTestResult] = useState<string | null>(null);
  const [biometricAvailable, setBiometricAvailable] = useState(false);
  const [saving, setSaving]       = useState(false);

  useEffect(() => {
    (async () => {
      const cfg = await loadConfig();
      setConfig(cfg);
      setServerUrl(cfg.serverUrl);
      const hardware = await LocalAuthentication.hasHardwareAsync();
      const enrolled = await LocalAuthentication.isEnrolledAsync();
      setBiometricAvailable(hardware && enrolled);
    })();
  }, []);

  const update = useCallback((patch: Partial<AppConfig>) => {
    setConfig(prev => ({ ...prev, ...patch }));
  }, []);

  const save = useCallback(async () => {
    setSaving(true);
    try {
      await saveConfig({ ...config, serverUrl });
    } finally {
      setSaving(false);
    }
  }, [config, serverUrl]);

  const testConnection = useCallback(async () => {
    setTesting(true);
    setTestResult(null);
    try {
      await saveConfig({ serverUrl });
      const result = await healthCheck();
      setTestResult(result.ok
        ? `Connected (${result.latencyMs}ms) — ${result.service || 'auth_service'}`
        : 'Server returned an error'
      );
    } catch (e: any) {
      setTestResult(`Failed: ${e.message}`);
    } finally {
      setTesting(false);
    }
  }, [serverUrl]);

  const toggleBiometric = useCallback(async (enabled: boolean) => {
    if (enabled) {
      const result = await LocalAuthentication.authenticateAsync({ promptMessage: 'Verify to enable biometric unlock' });
      if (!result.success) return;
      const key = await deriveVaultKey('');
      await storeKeyWithBiometrics(key);
    }
    update({ biometricEnabled: enabled });
    await saveConfig({ biometricEnabled: enabled });
  }, [update]);

  const handleWipeVault = useCallback(() => {
    Alert.alert(
      'Reset Vault',
      'This permanently deletes all TOTP accounts and settings. This cannot be undone.',
      [
        { text: 'Cancel', style: 'cancel' },
        { text: 'Delete Everything', style: 'destructive', onPress: async () => {
          await wipeVault();
          Alert.alert('Vault Reset', 'All data has been deleted. Restart the app.');
        }},
      ]
    );
  }, []);

  return (
    <SafeAreaView style={styles.container}>
      <View style={styles.header}>
        <Text style={styles.headerTitle}>Settings</Text>
      </View>
      <ScrollView contentContainerStyle={{ padding: 20, paddingBottom: 40 }}>

        {/* ── Server ── */}
        <Section title="SCHICHTID SERVER">
          <View style={styles.card}>
            <Text style={styles.fieldLabel}>Server URL (auth_service)</Text>
            <TextInput
              value={serverUrl}
              onChangeText={setServerUrl}
              placeholder="http://localhost:18081"
              placeholderTextColor="#4b5563"
              autoCapitalize="none"
              keyboardType="url"
              style={styles.input}
            />
            {testResult && (
              <Text style={[styles.testResult, { color: testResult.startsWith('Connected') ? '#22c55e' : '#ef4444' }]}>
                {testResult}
              </Text>
            )}
            <View style={{ flexDirection: 'row', gap: 10, marginTop: 4 }}>
              <TouchableOpacity style={styles.btnOutline} onPress={testConnection} disabled={testing}>
                {testing ? <ActivityIndicator color="#818cf8" size="small" /> : <Text style={styles.btnOutlineText}>Test</Text>}
              </TouchableOpacity>
              <TouchableOpacity style={styles.btnPrimary} onPress={save} disabled={saving}>
                {saving ? <ActivityIndicator color="white" size="small" /> : <Text style={styles.btnPrimaryText}>Save</Text>}
              </TouchableOpacity>
            </View>
          </View>
        </Section>

        {/* ── Security ── */}
        <Section title="SECURITY">
          <View style={styles.card}>
            {biometricAvailable && (
              <ToggleRow
                label="Biometric Unlock"
                description="Use Face ID / fingerprint to unlock vault"
                value={config.biometricEnabled}
                onChange={toggleBiometric}
              />
            )}
            <ToggleRow
              label="Auto-Lock"
              description="Lock vault when app moves to background"
              value={config.autoLock}
              onChange={v => { update({ autoLock: v }); saveConfig({ autoLock: v }); }}
            />
            {config.autoLock && (
              <View style={{ marginTop: 4 }}>
                <Text style={styles.fieldLabel}>Auto-lock delay</Text>
                <View style={{ flexDirection: 'row', gap: 8 }}>
                  {[1, 5, 15, 30].map(min => (
                    <TouchableOpacity
                      key={min}
                      style={[styles.chip, config.autoLockDelay === min && styles.chipActive]}
                      onPress={() => { update({ autoLockDelay: min }); saveConfig({ autoLockDelay: min }); }}
                    >
                      <Text style={[styles.chipText, config.autoLockDelay === min && styles.chipTextActive]}>{min}m</Text>
                    </TouchableOpacity>
                  ))}
                </View>
              </View>
            )}
          </View>
        </Section>

        {/* ── Preferences ── */}
        <Section title="PREFERENCES">
          <View style={styles.card}>
            <ToggleRow
              label="Haptic Feedback"
              description="Vibrate when copying codes"
              value={config.haptics}
              onChange={v => { update({ haptics: v }); saveConfig({ haptics: v }); }}
            />
            <ToggleRow
              label="Push Notifications"
              description="Receive OTP codes via push (when online)"
              value={config.notifications}
              onChange={v => { update({ notifications: v }); saveConfig({ notifications: v }); }}
            />
          </View>
        </Section>

        {/* ── Theme ── */}
        <Section title="APPEARANCE">
          <View style={styles.card}>
            <Text style={styles.fieldLabel}>Theme</Text>
            <View style={{ flexDirection: 'row', gap: 8, marginTop: 4 }}>
              {(['dark', 'light', 'system'] as const).map(t => (
                <TouchableOpacity
                  key={t}
                  style={[styles.chip, config.theme === t && styles.chipActive]}
                  onPress={() => { update({ theme: t }); saveConfig({ theme: t }); }}
                >
                  <Text style={[styles.chipText, config.theme === t && styles.chipTextActive]}>
                    {t.charAt(0).toUpperCase() + t.slice(1)}
                  </Text>
                </TouchableOpacity>
              ))}
            </View>
          </View>
        </Section>

        {/* ── Danger Zone ── */}
        <Section title="DANGER ZONE">
          <TouchableOpacity style={styles.dangerBtn} onPress={handleWipeVault}>
            <Text style={styles.dangerBtnText}>Reset Vault & Delete All Data</Text>
          </TouchableOpacity>
        </Section>

        {/* ── About ── */}
        <View style={styles.about}>
          <Text style={styles.aboutTitle}>SchichtID Authenticator</Text>
          <Text style={styles.aboutVersion}>Version 1.0.0</Text>
          <Text style={styles.aboutDesc}>TOTP codes are generated entirely offline using RFC 6238. Your secrets never leave this device.</Text>
        </View>

      </ScrollView>
    </SafeAreaView>
  );
}

function Section({ title, children }: { title: string; children: React.ReactNode }) {
  return (
    <View style={{ marginBottom: 20 }}>
      <Text style={styles.sectionTitle}>{title}</Text>
      {children}
    </View>
  );
}

function ToggleRow({ label, description, value, onChange }: {
  label: string; description?: string; value: boolean; onChange: (v: boolean) => void;
}) {
  return (
    <View style={styles.toggleRow}>
      <View style={{ flex: 1 }}>
        <Text style={styles.toggleLabel}>{label}</Text>
        {description && <Text style={styles.toggleDesc}>{description}</Text>}
      </View>
      <Switch
        value={value}
        onValueChange={onChange}
        trackColor={{ false: '#374151', true: '#4f46e5' }}
        thumbColor={value ? '#818cf8' : '#9ca3af'}
        ios_backgroundColor="#374151"
      />
    </View>
  );
}

const styles = StyleSheet.create({
  container:      { flex:1, backgroundColor:'#0f0f1a' },
  header:         { paddingHorizontal:20, paddingVertical:14, borderBottomWidth:1, borderBottomColor:'#2d3748' },
  headerTitle:    { color:'#e2e8f0', fontSize:22, fontWeight:'700' },
  sectionTitle:   { color:'#94a3b8', fontSize:11, fontWeight:'700', letterSpacing:0.8, textTransform:'uppercase', marginBottom:8 },
  card:           { backgroundColor:'#1a1a2e', borderWidth:1, borderColor:'#2d3748', borderRadius:14, padding:16, gap:12 },
  fieldLabel:     { color:'#94a3b8', fontSize:12, fontWeight:'600', marginBottom:5 },
  input:          { backgroundColor:'#252540', borderWidth:1, borderColor:'#374151', borderRadius:10, padding:11, color:'#e2e8f0', fontSize:14 },
  testResult:     { fontSize:12, marginTop:4 },
  btnPrimary:     { flex:1, backgroundColor:'#6366f1', paddingVertical:11, borderRadius:10, alignItems:'center' },
  btnPrimaryText: { color:'white', fontWeight:'700', fontSize:13 },
  btnOutline:     { flex:1, borderWidth:1, borderColor:'#374151', paddingVertical:11, borderRadius:10, alignItems:'center' },
  btnOutlineText: { color:'#94a3b8', fontWeight:'600', fontSize:13 },
  toggleRow:      { flexDirection:'row', alignItems:'center', justifyContent:'space-between', gap:12, paddingVertical:2 },
  toggleLabel:    { color:'#e2e8f0', fontSize:14, fontWeight:'500' },
  toggleDesc:     { color:'#64748b', fontSize:12, marginTop:1 },
  chip:           { paddingHorizontal:14, paddingVertical:7, borderRadius:8, borderWidth:1, borderColor:'#374151' },
  chipActive:     { backgroundColor:'rgba(99,102,241,0.2)', borderColor:'#6366f1' },
  chipText:       { color:'#94a3b8', fontSize:13, fontWeight:'600' },
  chipTextActive: { color:'#818cf8' },
  dangerBtn:      { backgroundColor:'rgba(239,68,68,0.12)', borderWidth:1, borderColor:'rgba(239,68,68,0.3)', borderRadius:12, padding:14, alignItems:'center' },
  dangerBtnText:  { color:'#ef4444', fontWeight:'700', fontSize:14 },
  about:          { alignItems:'center', paddingTop:20 },
  aboutTitle:     { color:'#e2e8f0', fontWeight:'700', fontSize:15 },
  aboutVersion:   { color:'#64748b', fontSize:12, marginTop:3, marginBottom:10 },
  aboutDesc:      { color:'#64748b', fontSize:12, textAlign:'center', lineHeight:18 },
});
