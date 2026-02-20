/**
 * SchichtID Authenticator — Codes Tab
 * Shows live TOTP codes for all accounts with animated countdown rings.
 */

import React, { useEffect, useState, useCallback, useRef } from 'react';
import {
  View, Text, StyleSheet, FlatList, TouchableOpacity,
  RefreshControl, ActivityIndicator, Alert,
} from 'react-native';
import { useFocusEffect } from 'expo-router';
import * as Clipboard from 'expo-clipboard';
import * as Haptics from 'expo-haptics';
import { SafeAreaView } from 'react-native-safe-area-context';
import { Svg, Circle } from 'react-native-svg';
import Animated, { useSharedValue, withTiming, useAnimatedStyle, Easing } from 'react-native-reanimated';

import { TOTPAccount, generateTOTP, TOTPResult, issuerColor } from '../../lib/totp';
import { loadAccounts, deleteAccount } from '../../lib/storage';

// ── Countdown Ring ────────────────────────────────────────────────────────────
const RADIUS = 14;
const CIRC   = 2 * Math.PI * RADIUS;

function CountdownRing({ remaining, period, progress }: { remaining: number; period: number; progress: number }) {
  const offset = CIRC * (1 - progress);
  const color  = remaining <= 5 ? '#ef4444' : remaining <= 10 ? '#f59e0b' : '#6366f1';
  return (
    <View style={{ width: 38, height: 38, alignItems: 'center', justifyContent: 'center' }}>
      <Svg width={38} height={38} viewBox="0 0 38 38" style={{ position: 'absolute', transform: [{ rotate: '-90deg' }] }}>
        <Circle cx={19} cy={19} r={RADIUS} stroke="#2d3748" strokeWidth={3} fill="none" />
        <Circle
          cx={19} cy={19} r={RADIUS}
          stroke={color}
          strokeWidth={3}
          fill="none"
          strokeDasharray={`${CIRC} ${CIRC}`}
          strokeDashoffset={offset}
          strokeLinecap="round"
        />
      </Svg>
      <Text style={{ color: '#94a3b8', fontSize: 9, fontWeight: '700' }}>{remaining}</Text>
    </View>
  );
}

// ── Account Card ──────────────────────────────────────────────────────────────
interface AccountState {
  account: TOTPAccount;
  result: TOTPResult | null;
}

function AccountCard({
  accountState,
  onCopy,
  onDelete,
}: {
  accountState: AccountState;
  onCopy: (code: string, label: string) => void;
  onDelete: (id: string) => void;
}) {
  const { account, result } = accountState;
  const color  = account.iconColor || issuerColor(account.issuer || account.label);
  const letter = (account.issuer || account.label).charAt(0).toUpperCase();

  const mid     = Math.floor((account.digits ?? 6) / 2);
  const display = result ? result.rawCode.slice(0, mid) + ' ' + result.rawCode.slice(mid) : '••• •••';
  const codeColor = result
    ? result.remaining <= 5  ? '#ef4444'
    : result.remaining <= 10 ? '#f59e0b'
    : '#e2e8f0'
    : '#64748b';

  return (
    <TouchableOpacity
      style={styles.card}
      onLongPress={() => Alert.alert(
        account.issuer || account.label,
        'Delete this account?',
        [
          { text: 'Cancel', style: 'cancel' },
          { text: 'Delete', style: 'destructive', onPress: () => onDelete(account.id) },
        ]
      )}
      activeOpacity={0.9}
    >
      {/* Avatar */}
      <View style={[styles.avatar, { backgroundColor: color }]}>
        <Text style={styles.avatarText}>{letter}</Text>
      </View>

      {/* Account info */}
      <View style={styles.cardMiddle}>
        <Text style={styles.issuer} numberOfLines={1}>{account.issuer || account.label}</Text>
        {account.issuer ? <Text style={styles.label} numberOfLines={1}>{account.label}</Text> : null}
        <Text style={[styles.code, { color: codeColor }]}>{display}</Text>
      </View>

      {/* Countdown + copy */}
      <View style={styles.cardRight}>
        {result && (
          <CountdownRing
            remaining={result.remaining}
            period={account.period ?? 30}
            progress={result.progress}
          />
        )}
        <TouchableOpacity
          style={styles.copyBtn}
          onPress={() => result && onCopy(result.rawCode, account.issuer || account.label)}
          hitSlop={{ top: 8, bottom: 8, left: 8, right: 8 }}
        >
          <Text style={styles.copyText}>Copy</Text>
        </TouchableOpacity>
      </View>
    </TouchableOpacity>
  );
}

// ── Main Screen ───────────────────────────────────────────────────────────────
export default function CodesScreen() {
  const [accountStates, setAccountStates] = useState<AccountState[]>([]);
  const [loading, setLoading]   = useState(true);
  const [copied, setCopied]     = useState<string | null>(null);
  const tickRef = useRef<ReturnType<typeof setInterval> | null>(null);

  const load = useCallback(async () => {
    setLoading(true);
    try {
      const accounts = await loadAccounts();
      setAccountStates(accounts.map(acc => ({ account: acc, result: null })));
    } finally {
      setLoading(false);
    }
  }, []);

  useFocusEffect(useCallback(() => {
    load();
    return () => {
      if (tickRef.current) clearInterval(tickRef.current);
    };
  }, []));

  // Tick every second to update codes
  useEffect(() => {
    function tick() {
      setAccountStates(prev =>
        prev.map(s => {
          try {
            const result = generateTOTP(s.account);
            return { ...s, result };
          } catch {
            return s;
          }
        })
      );
    }
    tick();
    tickRef.current = setInterval(tick, 1000);
    return () => { if (tickRef.current) clearInterval(tickRef.current); };
  }, [accountStates.length]);

  const handleCopy = useCallback(async (code: string, label: string) => {
    await Clipboard.setStringAsync(code);
    await Haptics.notificationAsync(Haptics.NotificationFeedbackType.Success);
    setCopied(label);
    setTimeout(() => setCopied(null), 2000);
  }, []);

  const handleDelete = useCallback(async (id: string) => {
    await deleteAccount(id);
    setAccountStates(prev => prev.filter(s => s.account.id !== id));
    await Haptics.notificationAsync(Haptics.NotificationFeedbackType.Warning);
  }, []);

  if (loading) {
    return (
      <SafeAreaView style={styles.container}>
        <ActivityIndicator color="#6366f1" size="large" style={{ flex: 1 }} />
      </SafeAreaView>
    );
  }

  return (
    <SafeAreaView style={styles.container}>
      {/* Header */}
      <View style={styles.header}>
        <Text style={styles.headerTitle}>Authenticator</Text>
        {copied && <Text style={styles.copiedBadge}>Copied {copied}</Text>}
      </View>

      {/* Empty state */}
      {accountStates.length === 0 && (
        <View style={styles.empty}>
          <Text style={styles.emptyEmoji}>🔐</Text>
          <Text style={styles.emptyTitle}>No accounts yet</Text>
          <Text style={styles.emptySubtitle}>Tap the Scan tab to add your first TOTP account by scanning a QR code.</Text>
        </View>
      )}

      {/* Account list */}
      <FlatList
        data={accountStates}
        keyExtractor={s => s.account.id}
        renderItem={({ item }) => (
          <AccountCard
            accountState={item}
            onCopy={handleCopy}
            onDelete={handleDelete}
          />
        )}
        contentContainerStyle={{ padding: 16, paddingBottom: 24 }}
        refreshControl={<RefreshControl refreshing={false} onRefresh={load} tintColor="#6366f1" />}
        ItemSeparatorComponent={() => <View style={{ height: 10 }} />}
        showsVerticalScrollIndicator={false}
      />
    </SafeAreaView>
  );
}

const styles = StyleSheet.create({
  container:   { flex:1, backgroundColor:'#0f0f1a' },
  header:      { flexDirection:'row', alignItems:'center', justifyContent:'space-between', paddingHorizontal:20, paddingVertical:14, borderBottomWidth:1, borderBottomColor:'#2d3748' },
  headerTitle: { color:'#e2e8f0', fontSize:22, fontWeight:'700' },
  copiedBadge: { color:'#22c55e', fontSize:12, fontWeight:'600', backgroundColor:'rgba(34,197,94,0.12)', paddingHorizontal:10, paddingVertical:4, borderRadius:10 },
  card:        { backgroundColor:'#1a1a2e', borderWidth:1, borderColor:'#2d3748', borderRadius:14, padding:14, flexDirection:'row', alignItems:'center', gap:12 },
  avatar:      { width:42, height:42, borderRadius:12, alignItems:'center', justifyContent:'center', flexShrink:0 },
  avatarText:  { color:'white', fontSize:18, fontWeight:'700' },
  cardMiddle:  { flex:1, gap:2 },
  issuer:      { color:'#818cf8', fontSize:11, fontWeight:'700', textTransform:'uppercase', letterSpacing:0.6 },
  label:       { color:'#94a3b8', fontSize:11 },
  code:        { fontSize:26, fontWeight:'700', letterSpacing:4, fontVariant:['tabular-nums'], marginTop:2 },
  cardRight:   { alignItems:'center', gap:8, flexShrink:0 },
  copyBtn:     { backgroundColor:'rgba(99,102,241,0.15)', paddingHorizontal:10, paddingVertical:5, borderRadius:7, borderWidth:1, borderColor:'rgba(99,102,241,0.3)' },
  copyText:    { color:'#818cf8', fontSize:11, fontWeight:'600' },
  empty:       { flex:1, alignItems:'center', justifyContent:'center', padding:40 },
  emptyEmoji:  { fontSize:52, marginBottom:16 },
  emptyTitle:  { color:'#e2e8f0', fontSize:18, fontWeight:'700', marginBottom:8 },
  emptySubtitle: { color:'#94a3b8', fontSize:14, textAlign:'center', lineHeight:20 },
});
