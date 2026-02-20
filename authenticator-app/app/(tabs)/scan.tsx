/**
 * SchichtID Authenticator — QR Scan Tab
 * Scans otpauth:// QR codes and adds accounts to the encrypted vault.
 * Also supports manual entry.
 */

import React, { useState, useEffect, useCallback } from 'react';
import {
  View, Text, StyleSheet, TextInput, TouchableOpacity,
  ScrollView, Alert, ActivityIndicator, KeyboardAvoidingView, Platform,
} from 'react-native';
import { CameraView, useCameraPermissions } from 'expo-camera';
import { SafeAreaView } from 'react-native-safe-area-context';
import * as Haptics from 'expo-haptics';
import { router } from 'expo-router';

import { parseOtpauthUri, validateSecret, issuerColor, TOTPAccount } from '../../lib/totp';
import { upsertAccount } from '../../lib/storage';

type Mode = 'scan' | 'manual' | 'confirm';

export default function ScanScreen() {
  const [mode, setMode]           = useState<Mode>('scan');
  const [permission, requestPerm] = useCameraPermissions();
  const [scanned, setScanned]     = useState(false);
  const [pending, setPending]     = useState<Partial<TOTPAccount> | null>(null);
  const [saving, setSaving]       = useState(false);

  // Manual form state
  const [issuer, setIssuer]   = useState('');
  const [label, setLabel]     = useState('');
  const [secret, setSecret]   = useState('');
  const [period, setPeriod]   = useState('30');
  const [digits, setDigits]   = useState('6');
  const [formErr, setFormErr] = useState('');

  // ── QR scan ────────────────────────────────────────────────────────────────
  const handleBarcode = useCallback(({ data }: { data: string }) => {
    if (scanned) return;
    setScanned(true);
    try {
      const parsed = parseOtpauthUri(data);
      setPending(parsed);
      setMode('confirm');
      Haptics.notificationAsync(Haptics.NotificationFeedbackType.Success);
    } catch {
      Alert.alert('Invalid QR Code', 'This does not appear to be an otpauth:// code.', [
        { text: 'Try Again', onPress: () => setScanned(false) },
      ]);
    }
  }, [scanned]);

  // ── Save account ───────────────────────────────────────────────────────────
  const save = useCallback(async (data: Partial<TOTPAccount>) => {
    if (!data.secret || !data.label) return;
    setSaving(true);
    try {
      const account: TOTPAccount = {
        id:        crypto.randomUUID?.() ?? `${Date.now()}-${Math.random()}`,
        issuer:    data.issuer || '',
        label:     data.label,
        secret:    data.secret.toUpperCase().replace(/\s/g, ''),
        algorithm: data.algorithm ?? 'SHA1',
        digits:    (data.digits ?? 6) as 6 | 7 | 8,
        period:    (data.period ?? 30) as 15 | 30 | 60,
        addedAt:   Date.now(),
        iconColor: issuerColor(data.issuer || data.label),
      };
      await upsertAccount(account);
      await Haptics.notificationAsync(Haptics.NotificationFeedbackType.Success);
      Alert.alert('Account Added', `${account.issuer || account.label} has been added.`, [
        { text: 'Go to Codes', onPress: () => router.push('/(tabs)/') },
        { text: 'Add Another', onPress: () => { setMode('scan'); setScanned(false); setPending(null); } },
      ]);
    } catch (e: any) {
      Alert.alert('Error', e.message || 'Failed to save account');
    } finally {
      setSaving(false);
    }
  }, []);

  const handleManualSubmit = useCallback(() => {
    setFormErr('');
    if (!label.trim()) { setFormErr('Account label is required'); return; }
    if (!validateSecret(secret.trim())) { setFormErr('Invalid Base32 secret'); return; }
    save({ issuer: issuer.trim(), label: label.trim(), secret: secret.trim(), period: parseInt(period, 10) as any, digits: parseInt(digits, 10) as any });
  }, [issuer, label, secret, period, digits, save]);

  // ── Permission not granted ─────────────────────────────────────────────────
  if (!permission) return <View style={styles.container}><ActivityIndicator color="#6366f1" /></View>;

  if (!permission.granted && mode === 'scan') {
    return (
      <SafeAreaView style={styles.container}>
        <View style={styles.permWrap}>
          <Text style={styles.permEmoji}>📷</Text>
          <Text style={styles.permTitle}>Camera Access Required</Text>
          <Text style={styles.permDesc}>Grant camera permission to scan QR codes.</Text>
          <TouchableOpacity style={styles.permBtn} onPress={requestPerm}>
            <Text style={styles.permBtnText}>Grant Permission</Text>
          </TouchableOpacity>
          <TouchableOpacity style={styles.manualLink} onPress={() => setMode('manual')}>
            <Text style={styles.manualLinkText}>Enter manually instead</Text>
          </TouchableOpacity>
        </View>
      </SafeAreaView>
    );
  }

  // ── Confirm screen (after scan) ────────────────────────────────────────────
  if (mode === 'confirm' && pending) {
    return (
      <SafeAreaView style={styles.container}>
        <View style={styles.header}>
          <Text style={styles.headerTitle}>Confirm Account</Text>
        </View>
        <View style={styles.confirmCard}>
          <View style={[styles.confirmAvatar, { backgroundColor: issuerColor(pending.issuer || pending.label || '') }]}>
            <Text style={styles.confirmAvatarText}>{(pending.issuer || pending.label || '?').charAt(0).toUpperCase()}</Text>
          </View>
          <Text style={styles.confirmIssuer}>{pending.issuer || 'Unknown'}</Text>
          <Text style={styles.confirmLabel}>{pending.label}</Text>
          <View style={styles.confirmMeta}>
            <Text style={styles.confirmMetaItem}>Period: {pending.period ?? 30}s</Text>
            <Text style={styles.confirmMetaDot}>·</Text>
            <Text style={styles.confirmMetaItem}>{pending.digits ?? 6} digits</Text>
            <Text style={styles.confirmMetaDot}>·</Text>
            <Text style={styles.confirmMetaItem}>{pending.algorithm ?? 'SHA1'}</Text>
          </View>
          {saving
            ? <ActivityIndicator color="#6366f1" style={{ marginTop: 20 }} />
            : (
              <>
                <TouchableOpacity style={styles.addBtn} onPress={() => save(pending)}>
                  <Text style={styles.addBtnText}>Add Account</Text>
                </TouchableOpacity>
                <TouchableOpacity style={styles.cancelLink} onPress={() => { setMode('scan'); setScanned(false); setPending(null); }}>
                  <Text style={styles.cancelLinkText}>Scan again</Text>
                </TouchableOpacity>
              </>
            )}
        </View>
      </SafeAreaView>
    );
  }

  // ── Manual entry ───────────────────────────────────────────────────────────
  if (mode === 'manual') {
    return (
      <SafeAreaView style={styles.container}>
        <View style={styles.header}>
          <TouchableOpacity onPress={() => setMode('scan')}><Text style={styles.backLink}>← Scan</Text></TouchableOpacity>
          <Text style={styles.headerTitle}>Manual Entry</Text>
          <View style={{ width: 50 }} />
        </View>
        <KeyboardAvoidingView style={{ flex: 1 }} behavior={Platform.OS === 'ios' ? 'padding' : 'height'}>
          <ScrollView contentContainerStyle={{ padding: 20 }}>
            <Field label="Issuer / Service" value={issuer} onChange={setIssuer} placeholder="Google, GitHub…" />
            <Field label="Account Label *" value={label} onChange={setLabel} placeholder="you@example.com" />
            <Field label="Secret Key (Base32) *" value={secret} onChange={setSecret} placeholder="JBSWY3DPEHPK3PXP" autoCapitalize="characters" />
            <View style={{ flexDirection: 'row', gap: 12 }}>
              <View style={{ flex: 1 }}><Field label="Period (s)" value={period} onChange={setPeriod} placeholder="30" keyboardType="numeric" /></View>
              <View style={{ flex: 1 }}><Field label="Digits" value={digits} onChange={setDigits} placeholder="6" keyboardType="numeric" /></View>
            </View>
            {formErr ? <Text style={styles.errText}>{formErr}</Text> : null}
            {saving
              ? <ActivityIndicator color="#6366f1" style={{ marginTop: 16 }} />
              : (
                <TouchableOpacity style={styles.addBtn} onPress={handleManualSubmit}>
                  <Text style={styles.addBtnText}>Add Account</Text>
                </TouchableOpacity>
              )}
          </ScrollView>
        </KeyboardAvoidingView>
      </SafeAreaView>
    );
  }

  // ── QR Scanner ─────────────────────────────────────────────────────────────
  return (
    <SafeAreaView style={styles.container}>
      <View style={styles.header}>
        <Text style={styles.headerTitle}>Scan QR Code</Text>
      </View>
      <View style={{ flex: 1, position: 'relative' }}>
        <CameraView
          style={StyleSheet.absoluteFillObject}
          facing="back"
          onBarcodeScanned={scanned ? undefined : handleBarcode}
          barcodeScannerSettings={{ barcodeTypes: ['qr'] }}
        />
        {/* Viewfinder overlay */}
        <View style={styles.overlay}>
          <View style={styles.viewfinder}>
            <View style={[styles.corner, styles.topLeft]} />
            <View style={[styles.corner, styles.topRight]} />
            <View style={[styles.corner, styles.bottomLeft]} />
            <View style={[styles.corner, styles.bottomRight]} />
          </View>
          <Text style={styles.scanHint}>Point at an otpauth:// QR code</Text>
        </View>
      </View>
      <View style={styles.scanFooter}>
        <TouchableOpacity style={styles.manualBtn} onPress={() => setMode('manual')}>
          <Text style={styles.manualBtnText}>Enter code manually</Text>
        </TouchableOpacity>
      </View>
    </SafeAreaView>
  );
}

function Field({ label, value, onChange, placeholder, autoCapitalize = 'none', keyboardType = 'default' }: any) {
  return (
    <View style={{ marginBottom: 14 }}>
      <Text style={{ color: '#94a3b8', fontSize: 12, fontWeight: '600', marginBottom: 5 }}>{label}</Text>
      <TextInput
        value={value} onChangeText={onChange} placeholder={placeholder}
        placeholderTextColor="#4b5563" autoCapitalize={autoCapitalize}
        keyboardType={keyboardType}
        style={{ backgroundColor: '#1a1a2e', borderWidth: 1, borderColor: '#2d3748', borderRadius: 10, padding: 11, color: '#e2e8f0', fontSize: 14 }}
      />
    </View>
  );
}

const styles = StyleSheet.create({
  container:        { flex:1, backgroundColor:'#0f0f1a' },
  header:           { flexDirection:'row', alignItems:'center', justifyContent:'space-between', paddingHorizontal:20, paddingVertical:14, borderBottomWidth:1, borderBottomColor:'#2d3748' },
  headerTitle:      { color:'#e2e8f0', fontSize:18, fontWeight:'700' },
  backLink:         { color:'#818cf8', fontSize:14, fontWeight:'600' },
  overlay:          { position:'absolute', inset:0, alignItems:'center', justifyContent:'center' },
  viewfinder:       { width:240, height:240, position:'relative' },
  corner:           { position:'absolute', width:28, height:28, borderColor:'#6366f1', borderWidth:3 },
  topLeft:          { top:0, left:0, borderRightWidth:0, borderBottomWidth:0, borderTopLeftRadius:6 },
  topRight:         { top:0, right:0, borderLeftWidth:0, borderBottomWidth:0, borderTopRightRadius:6 },
  bottomLeft:       { bottom:0, left:0, borderRightWidth:0, borderTopWidth:0, borderBottomLeftRadius:6 },
  bottomRight:      { bottom:0, right:0, borderLeftWidth:0, borderTopWidth:0, borderBottomRightRadius:6 },
  scanHint:         { color:'white', fontSize:13, marginTop:20, textShadowColor:'rgba(0,0,0,0.8)', textShadowOffset:{width:0,height:1}, textShadowRadius:4 },
  scanFooter:       { padding:20, backgroundColor:'#0f0f1a', borderTopWidth:1, borderTopColor:'#2d3748' },
  manualBtn:        { borderWidth:1, borderColor:'#374151', borderRadius:10, paddingVertical:12, alignItems:'center' },
  manualBtnText:    { color:'#94a3b8', fontSize:14, fontWeight:'600' },
  permWrap:         { flex:1, alignItems:'center', justifyContent:'center', padding:40 },
  permEmoji:        { fontSize:52, marginBottom:16 },
  permTitle:        { color:'#e2e8f0', fontSize:18, fontWeight:'700', marginBottom:8 },
  permDesc:         { color:'#94a3b8', fontSize:14, textAlign:'center', marginBottom:24 },
  permBtn:          { backgroundColor:'#6366f1', paddingVertical:13, paddingHorizontal:28, borderRadius:12 },
  permBtnText:      { color:'white', fontWeight:'700', fontSize:14 },
  manualLink:       { marginTop:16 },
  manualLinkText:   { color:'#818cf8', fontSize:13 },
  confirmCard:      { flex:1, alignItems:'center', justifyContent:'center', padding:32 },
  confirmAvatar:    { width:72, height:72, borderRadius:20, alignItems:'center', justifyContent:'center', marginBottom:16 },
  confirmAvatarText:{ color:'white', fontSize:30, fontWeight:'700' },
  confirmIssuer:    { color:'#818cf8', fontSize:12, fontWeight:'700', textTransform:'uppercase', letterSpacing:0.8, marginBottom:4 },
  confirmLabel:     { color:'#e2e8f0', fontSize:18, fontWeight:'600', marginBottom:12 },
  confirmMeta:      { flexDirection:'row', alignItems:'center', gap:6, marginBottom:32 },
  confirmMetaItem:  { color:'#94a3b8', fontSize:12 },
  confirmMetaDot:   { color:'#4b5563', fontSize:12 },
  addBtn:           { backgroundColor:'#6366f1', paddingVertical:14, paddingHorizontal:40, borderRadius:12, marginTop:8, width:'100%', alignItems:'center' },
  addBtnText:       { color:'white', fontWeight:'700', fontSize:15 },
  cancelLink:       { marginTop:14 },
  cancelLinkText:   { color:'#94a3b8', fontSize:13 },
  errText:          { color:'#ef4444', fontSize:13, marginBottom:10 },
});
